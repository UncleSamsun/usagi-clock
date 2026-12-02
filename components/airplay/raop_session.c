#include "raop_session.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raop_b64.h"
#include "raop_pcm.h"
#include "raop_sdp.h"

#define CHALLENGE_MAX 16

void raop_session_init(raop_session_t *s)
{
    memset(s, 0, sizeof(*s));
    s->volume = RAOP_VOLUME_DEFAULT;
}

static bool method_is(const rtsp_req_t *r, const char *m) { return strcmp(r->method, m) == 0; }

/* 값 안에서 "key=" 뒤 숫자. 없으면 0 */
static uint16_t param_u16(const char *v, size_t n, const char *key)
{
    size_t klen = strlen(key);
    for (size_t i = 0; i + klen <= n; i++) {
        if ((i == 0 || v[i - 1] == ';') && memcmp(v + i, key, klen) == 0) {
            unsigned long x = 0;
            size_t j = i + klen;
            while (j < n && v[j] >= '0' && v[j] <= '9' && x <= 65535) {
                x = x * 10 + (unsigned long)(v[j] - '0');
                j++;
            }
            return x <= 65535 ? (uint16_t)x : 0;
        }
    }
    return 0;
}

/* "RTP-Info: seq=N;rtptime=…"의 N */
static void take_start_seq(raop_session_t *s, const rtsp_req_t *req)
{
    size_t n = 0;
    const char *v = rtsp_header(req, "RTP-Info", &n);
    s->has_start_seq = false;
    if (v == NULL) {
        return;
    }
    for (size_t i = 0; i + 4 <= n; i++) {
        if ((i == 0 || v[i - 1] == ';' || v[i - 1] == ' ') && memcmp(v + i, "seq=", 4) == 0 && i + 4 < n &&
            v[i + 4] >= '0' && v[i + 4] <= '9') {
            s->start_seq = param_u16(v + i, n - i, "seq=");
            s->has_start_seq = true;
            return;
        }
    }
}

/* Apple-Challenge → Apple-Response 헤더 줄. 실패면 false(헤더 없이 응답) */
static bool apple_response(const char *chal, size_t chal_len, const raop_env_t *env, const raop_crypto_t *c,
                           char *line, size_t cap)
{
    uint8_t msg[CHALLENGE_MAX + 16 + 6];
    uint8_t ch[CHALLENGE_MAX + 4];
    size_t n = raop_b64_decode(chal, chal_len, ch, sizeof(ch));
    if (n == 0 || n > CHALLENGE_MAX || (env->ip_len != 4 && env->ip_len != 16)) {
        return false;
    }
    memset(msg, 0, sizeof(msg));
    memcpy(msg, ch, n);
    memcpy(msg + n, env->ip, env->ip_len);
    memcpy(msg + n + env->ip_len, env->mac, 6);
    size_t len = n + env->ip_len + 6;
    if (len < 32) {
        len = 32;   /* 나머지는 0 */
    }
    uint8_t sig[512];
    size_t sig_len = c->sign(c->ctx, msg, len, sig, sizeof(sig));
    if (sig_len == 0) {
        return false;
    }
    char b64[700];
    if (raop_b64_encode(sig, sig_len, b64, sizeof(b64), false) == 0) {
        return false;
    }
    int w = snprintf(line, cap, "Apple-Response: %s\r\n", b64);
    return w > 0 && (size_t)w < cap;
}

static int do_announce(raop_session_t *s, const rtsp_req_t *req, const raop_env_t *env, const raop_crypto_t *c,
                       uint32_t *act)
{
    if (!env->enabled) {
        return 403;
    }
    if (env->alarm_busy) {
        return 453;
    }
    static raop_sdp_t sdp;   /* 512바이트 키 버퍼가 있어 스택 대신 정적(세션은 RTSP 작업 하나에서만) */
    raop_sdp_result_t r = raop_sdp_parse(req->body != NULL ? req->body : "", req->body_len, &sdp);
    if (r == RAOP_SDP_UNSUPPORTED) {
        return 415;
    }
    if (r != RAOP_SDP_OK) {
        return 400;
    }
    uint8_t key[16];
    if (sdp.encrypted && !c->decrypt_key(c->ctx, sdp.aes_key_enc, sdp.aes_key_enc_len, key)) {
        return 400;
    }
    if (s->state == RAOP_READY || s->state == RAOP_PLAYING) {
        *act |= RAOP_ACT_END;   /* 같은 연결에서 새 재생: 이전 스트림을 끝낸다 */
    }
    s->encrypted = sdp.encrypted;
    if (sdp.encrypted) {
        memcpy(s->key, key, 16);
        memcpy(s->iv, sdp.aes_iv, 16);
    } else {
        memset(s->key, 0, 16);
        memset(s->iv, 0, 16);
    }
    raop_alac_cookie(sdp.fmtp, s->cookie);
    s->state = RAOP_ANNOUNCED;
    return 200;
}

static void do_set_parameter(raop_session_t *s, const rtsp_req_t *req, uint32_t *act)
{
    static const char key[] = "volume:";
    const size_t klen = sizeof(key) - 1;
    if (req->body == NULL || req->body_len <= klen || memcmp(req->body, key, klen) != 0) {
        return;   /* 메타데이터·그림·진행 정보는 무시 */
    }
    char num[32];
    size_t n = req->body_len - klen;
    if (n >= sizeof(num)) {
        n = sizeof(num) - 1;
    }
    memcpy(num, req->body + klen, n);
    num[n] = '\0';
    char *endp = NULL;
    float db = strtof(num, &endp);
    if (endp == num) {
        return;
    }
    s->volume = raop_volume_from_db(db);
    *act |= RAOP_ACT_VOLUME;
}

uint32_t raop_session_handle(raop_session_t *s, const rtsp_req_t *req, const raop_env_t *env,
                             const raop_crypto_t *c, char *out, size_t cap, size_t *out_len)
{
    uint32_t act = 0;
    int code = 200;
    char extra[900] = "";

    if (req->cseq < 0) {
        code = 400;
    } else if (method_is(req, "OPTIONS")) {
        size_t n = 0;
        const char *chal = rtsp_header(req, "Apple-Challenge", &n);
        int w = snprintf(extra, sizeof(extra),
                         "Public: ANNOUNCE, SETUP, RECORD, PAUSE, FLUSH, TEARDOWN, OPTIONS, GET_PARAMETER, SET_PARAMETER\r\n");
        if (chal != NULL && w > 0) {
            apple_response(chal, n, env, c, extra + w, sizeof(extra) - (size_t)w);
        }
    } else if (method_is(req, "ANNOUNCE")) {
        code = do_announce(s, req, env, c, &act);
    } else if ((method_is(req, "SETUP") || method_is(req, "RECORD")) && env->alarm_busy) {
        code = 453;   /* ANNOUNCE 뒤에 알람 회차가 시작됐다(설계 4.2) */
    } else if (method_is(req, "SETUP")) {
        if (s->state != RAOP_ANNOUNCED) {
            code = 455;
        } else {
            size_t n = 0;
            const char *t = rtsp_header(req, "Transport", &n);
            s->client_control_port = t != NULL ? param_u16(t, n, "control_port=") : 0;
            snprintf(extra, sizeof(extra),
                     "Transport: RTP/AVP/UDP;unicast;mode=record;server_port=%u;control_port=%u;timing_port=%u\r\n"
                     "Session: 1\r\n"
                     "Audio-Jack-Status: connected; type=analog\r\n",
                     env->server_port, env->control_port, env->timing_port);
            s->state = RAOP_READY;
            act |= RAOP_ACT_OPEN_UDP;
        }
    } else if (method_is(req, "RECORD")) {
        if (s->state != RAOP_READY && s->state != RAOP_PLAYING) {
            code = 455;
        } else {
            snprintf(extra, sizeof(extra), "Audio-Latency: 88200\r\n");
            take_start_seq(s, req);
            s->state = RAOP_PLAYING;
            act |= RAOP_ACT_START;
        }
    } else if (method_is(req, "SET_PARAMETER")) {
        do_set_parameter(s, req, &act);
    } else if (method_is(req, "GET_PARAMETER")) {
        /* 200, 본문 없음 */
    } else if (method_is(req, "FLUSH")) {
        take_start_seq(s, req);
        act |= RAOP_ACT_FLUSH;
    } else if (method_is(req, "TEARDOWN")) {
        snprintf(extra, sizeof(extra), "Connection: close\r\n");
        s->state = RAOP_IDLE;
        act |= RAOP_ACT_END | RAOP_ACT_CLOSE;
    } else {
        code = 501;
    }

    *out_len = rtsp_build_response(out, cap, code, req->cseq < 0 ? 0 : req->cseq, extra, NULL, 0);
    return act;
}

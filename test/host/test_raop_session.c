#include <stdio.h>
#include <string.h>

#include "unity.h"

#include "raop_b64.h"
#include "raop_session.h"

/* ===== 가짜 암호 ===== */

static bool s_decrypt_fail;

static size_t fake_sign(void *ctx, const uint8_t *msg, size_t len, uint8_t *out, size_t cap)
{
    (void)ctx;
    if (len > cap) {
        return 0;
    }
    memcpy(out, msg, len);   /* 서명 대신 받은 내용을 그대로 */
    return len;
}

static bool fake_decrypt(void *ctx, const uint8_t *in, size_t len, uint8_t key[16])
{
    (void)ctx;
    if (s_decrypt_fail || len < 16) {
        return false;
    }
    memcpy(key, in, 16);
    return true;
}

static const raop_crypto_t CRYPTO = { .sign = fake_sign, .decrypt_key = fake_decrypt, .ctx = NULL };

static raop_session_t s_s;
static raop_env_t s_env;
static char s_out[2048];
static size_t s_out_len;

void setUp(void)
{
    s_decrypt_fail = false;
    raop_session_init(&s_s);
    memset(&s_env, 0, sizeof(s_env));
    s_env.enabled = true;
    const uint8_t ip[4] = { 192, 168, 0, 10 };
    memcpy(s_env.ip, ip, 4);
    s_env.ip_len = 4;
    for (int i = 0; i < 6; i++) {
        s_env.mac[i] = (uint8_t)(i + 1);
    }
    s_env.server_port = 6000;
    s_env.control_port = 6001;
    s_env.timing_port = 6002;
}

void tearDown(void) {}

/* 요청 문자열을 파싱해 처리한다. 응답 코드는 out에서 읽는다 */
static uint32_t send_req(const char *req)
{
    rtsp_req_t r;
    int n = rtsp_parse(req, strlen(req), &r);
    TEST_ASSERT_EQUAL_INT((int)strlen(req), n);
    return raop_session_handle(&s_s, &r, &s_env, &CRYPTO, s_out, sizeof(s_out), &s_out_len);
}

static int code(void)
{
    int c = 0;
    TEST_ASSERT_TRUE(s_out_len > 12);
    sscanf(s_out, "RTSP/1.0 %d", &c);
    return c;
}

static uint8_t s_key[256], s_iv[16];

static void announce_req(char *out, size_t cap, const char *fmtp, bool keys)
{
    char sdp[1024], key_b64[400], iv_b64[40];
    for (int i = 0; i < 256; i++) {
        s_key[i] = (uint8_t)(i + 1);
    }
    for (int i = 0; i < 16; i++) {
        s_iv[i] = (uint8_t)(0xF0 + i);
    }
    raop_b64_encode(s_key, sizeof(s_key), key_b64, sizeof(key_b64), false);
    raop_b64_encode(s_iv, sizeof(s_iv), iv_b64, sizeof(iv_b64), false);
    int n = snprintf(sdp, sizeof(sdp),
                     "v=0\r\no=iTunes 1 0 IN IP4 192.168.0.5\r\ns=iTunes\r\nc=IN IP4 192.168.0.5\r\nt=0 0\r\n"
                     "m=audio 0 RTP/AVP 96\r\na=rtpmap:96 AppleLossless\r\na=fmtp:%s\r\n%s%s%s%s%s%s",
                     fmtp, keys ? "a=rsaaeskey:" : "", keys ? key_b64 : "", keys ? "\r\n" : "",
                     keys ? "a=aesiv:" : "", keys ? iv_b64 : "", keys ? "\r\n" : "");
    snprintf(out, cap, "ANNOUNCE rtsp://192.168.0.10/1 RTSP/1.0\r\nCSeq: 2\r\nContent-Type: application/sdp\r\n"
                       "Content-Length: %d\r\n\r\n%s", n, sdp);
}

static const char FMTP_OK[] = "96 352 0 16 40 10 14 2 255 0 0 44100";
static const char SETUP_REQ[] = "SETUP rtsp://192.168.0.10/1 RTSP/1.0\r\nCSeq: 3\r\n"
                                "Transport: RTP/AVP/UDP;unicast;interleaved=0-1;mode=record;control_port=50001;timing_port=50002\r\n\r\n";
static const char RECORD_REQ[] = "RECORD rtsp://192.168.0.10/1 RTSP/1.0\r\nCSeq: 4\r\nRange: npt=0-\r\n"
                                 "RTP-Info: seq=100;rtptime=0\r\n\r\n";

static void announce_ok(void)
{
    char req[2048];
    announce_req(req, sizeof(req), FMTP_OK, true);
    send_req(req);
    TEST_ASSERT_EQUAL_INT(200, code());
}

/* 응답에서 "name: " 뒤 값(줄 끝까지)을 꺼낸다 */
static const char *header_value(const char *name, size_t *len)
{
    const char *p = strstr(s_out, name);
    if (p == NULL) {
        return NULL;
    }
    p += strlen(name);
    const char *e = strstr(p, "\r\n");
    *len = (size_t)(e - p);
    return p;
}

void test_options_challenge_response(void)
{
    send_req("OPTIONS * RTSP/1.0\r\nCSeq: 1\r\nApple-Challenge: QUJDREVGR0hJSktMTU5PUA\r\n\r\n");
    TEST_ASSERT_EQUAL_INT(200, code());
    TEST_ASSERT_NOT_NULL(strstr(s_out, "Public: ANNOUNCE, SETUP, RECORD"));
    size_t n = 0;
    const char *v = header_value("Apple-Response: ", &n);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_NULL(memchr(v, '=', n));
    uint8_t dec[64];
    TEST_ASSERT_EQUAL_size_t(32, raop_b64_decode(v, n, dec, sizeof(dec)));
    TEST_ASSERT_EQUAL_MEMORY("ABCDEFGHIJKLMNOP", dec, 16);
    const uint8_t tail[16] = { 192, 168, 0, 10, 1, 2, 3, 4, 5, 6, 0, 0, 0, 0, 0, 0 };
    TEST_ASSERT_EQUAL_HEX8_ARRAY(tail, dec + 16, 16);
}

void test_options_challenge_ipv6(void)
{
    s_env.ip_len = 16;
    memset(s_env.ip, 0xFE, 16);
    send_req("OPTIONS * RTSP/1.0\r\nCSeq: 1\r\nApple-Challenge: QUJDREVGR0hJSktMTU5PUA\r\n\r\n");
    size_t n = 0;
    const char *v = header_value("Apple-Response: ", &n);
    TEST_ASSERT_NOT_NULL(v);
    uint8_t dec[64];
    TEST_ASSERT_EQUAL_size_t(38, raop_b64_decode(v, n, dec, sizeof(dec)));
    TEST_ASSERT_EQUAL_HEX8(0xFE, dec[16]);
    TEST_ASSERT_EQUAL_HEX8(6, dec[37]);
}

void test_options_without_challenge(void)
{
    send_req("OPTIONS * RTSP/1.0\r\nCSeq: 1\r\n\r\n");
    TEST_ASSERT_EQUAL_INT(200, code());
    TEST_ASSERT_NULL(strstr(s_out, "Apple-Response"));
}

void test_options_bad_challenge_no_header(void)
{
    send_req("OPTIONS * RTSP/1.0\r\nCSeq: 1\r\nApple-Challenge: ***\r\n\r\n");
    TEST_ASSERT_EQUAL_INT(200, code());
    TEST_ASSERT_NULL(strstr(s_out, "Apple-Response"));
}

void test_full_session_flow(void)
{
    send_req("OPTIONS * RTSP/1.0\r\nCSeq: 1\r\n\r\n");
    TEST_ASSERT_EQUAL_INT(200, code());

    char req[2048];
    announce_req(req, sizeof(req), FMTP_OK, true);
    TEST_ASSERT_EQUAL_UINT32(0, send_req(req));
    TEST_ASSERT_EQUAL_INT(200, code());
    TEST_ASSERT_EQUAL_INT(RAOP_ANNOUNCED, s_s.state);
    TEST_ASSERT_TRUE(s_s.encrypted);
    TEST_ASSERT_EQUAL_MEMORY(s_key, s_s.key, 16);
    TEST_ASSERT_EQUAL_MEMORY(s_iv, s_s.iv, 16);
    TEST_ASSERT_EQUAL_HEX8(0x01, s_s.cookie[2]);
    TEST_ASSERT_EQUAL_HEX8(0x60, s_s.cookie[3]);
    TEST_ASSERT_EQUAL_HEX8(0x44, s_s.cookie[23]);

    TEST_ASSERT_EQUAL_UINT32(RAOP_ACT_OPEN_UDP, send_req(SETUP_REQ));
    TEST_ASSERT_EQUAL_INT(200, code());
    TEST_ASSERT_NOT_NULL(strstr(s_out, "server_port=6000;control_port=6001;timing_port=6002"));
    TEST_ASSERT_NOT_NULL(strstr(s_out, "Session: 1\r\n"));
    TEST_ASSERT_EQUAL_UINT16(50001, s_s.client_control_port);

    TEST_ASSERT_EQUAL_UINT32(RAOP_ACT_START, send_req(RECORD_REQ));
    TEST_ASSERT_EQUAL_INT(200, code());
    TEST_ASSERT_EQUAL_INT(RAOP_PLAYING, s_s.state);

    TEST_ASSERT_EQUAL_UINT8(50, s_s.volume);
    const char vol[] = "SET_PARAMETER rtsp://x/1 RTSP/1.0\r\nCSeq: 5\r\nContent-Type: text/parameters\r\n"
                       "Content-Length: 20\r\n\r\nvolume: -15.000000\r\n";
    TEST_ASSERT_EQUAL_UINT32(RAOP_ACT_VOLUME, send_req(vol));
    TEST_ASSERT_EQUAL_INT(200, code());
    TEST_ASSERT_EQUAL_UINT8(50, s_s.volume);
    const char mute[] = "SET_PARAMETER rtsp://x/1 RTSP/1.0\r\nCSeq: 6\r\nContent-Length: 20\r\n\r\nvolume: -144.00000\r\n";
    TEST_ASSERT_EQUAL_UINT32(RAOP_ACT_VOLUME, send_req(mute));
    TEST_ASSERT_EQUAL_UINT8(0, s_s.volume);

    TEST_ASSERT_EQUAL_UINT32(RAOP_ACT_FLUSH,
                             send_req("FLUSH rtsp://x/1 RTSP/1.0\r\nCSeq: 7\r\nRTP-Info: seq=200;rtptime=0\r\n\r\n"));
    TEST_ASSERT_EQUAL_INT(200, code());

    TEST_ASSERT_EQUAL_UINT32(0, send_req("GET_PARAMETER rtsp://x/1 RTSP/1.0\r\nCSeq: 8\r\n\r\n"));
    TEST_ASSERT_EQUAL_INT(200, code());

    TEST_ASSERT_EQUAL_UINT32(RAOP_ACT_END | RAOP_ACT_CLOSE, send_req("TEARDOWN rtsp://x/1 RTSP/1.0\r\nCSeq: 9\r\n\r\n"));
    TEST_ASSERT_EQUAL_INT(200, code());
    TEST_ASSERT_EQUAL_INT(RAOP_IDLE, s_s.state);
}

void test_set_parameter_metadata_ignored(void)
{
    const char meta[] = "SET_PARAMETER rtsp://x/1 RTSP/1.0\r\nCSeq: 5\r\nContent-Type: application/x-dmap-tagged\r\n"
                        "Content-Length: 4\r\n\r\nmlit";
    TEST_ASSERT_EQUAL_UINT32(0, send_req(meta));
    TEST_ASSERT_EQUAL_INT(200, code());
    const char bad[] = "SET_PARAMETER rtsp://x/1 RTSP/1.0\r\nCSeq: 6\r\nContent-Length: 10\r\n\r\nvolume: x\n";
    TEST_ASSERT_EQUAL_UINT32(0, send_req(bad));
    TEST_ASSERT_EQUAL_UINT8(50, s_s.volume);
}

void test_announce_unencrypted(void)
{
    char req[2048];
    announce_req(req, sizeof(req), FMTP_OK, false);
    send_req(req);
    TEST_ASSERT_EQUAL_INT(200, code());
    TEST_ASSERT_FALSE(s_s.encrypted);
}

void test_announce_while_alarm(void)
{
    s_env.alarm_busy = true;
    char req[2048];
    announce_req(req, sizeof(req), FMTP_OK, true);
    send_req(req);
    TEST_ASSERT_EQUAL_INT(453, code());
    TEST_ASSERT_EQUAL_INT(RAOP_IDLE, s_s.state);
}

void test_announce_disabled(void)
{
    s_env.enabled = false;
    char req[2048];
    announce_req(req, sizeof(req), FMTP_OK, true);
    send_req(req);
    TEST_ASSERT_EQUAL_INT(403, code());
}

void test_announce_unsupported(void)
{
    char req[2048];
    announce_req(req, sizeof(req), "96 352 0 16 40 10 14 2 255 0 0 48000", true);
    send_req(req);
    TEST_ASSERT_EQUAL_INT(415, code());
}

void test_announce_bad_sdp(void)
{
    send_req("ANNOUNCE rtsp://x/1 RTSP/1.0\r\nCSeq: 2\r\nContent-Length: 5\r\n\r\nv=0\r\n");
    TEST_ASSERT_EQUAL_INT(400, code());
}

void test_announce_key_fail(void)
{
    s_decrypt_fail = true;
    char req[2048];
    announce_req(req, sizeof(req), FMTP_OK, true);
    send_req(req);
    TEST_ASSERT_EQUAL_INT(400, code());
    TEST_ASSERT_EQUAL_INT(RAOP_IDLE, s_s.state);
}

void test_setup_before_announce(void)
{
    send_req(SETUP_REQ);
    TEST_ASSERT_EQUAL_INT(455, code());
}

void test_record_before_setup(void)
{
    announce_ok();
    send_req(RECORD_REQ);
    TEST_ASSERT_EQUAL_INT(455, code());
}

void test_setup_without_transport(void)
{
    announce_ok();
    TEST_ASSERT_EQUAL_UINT32(RAOP_ACT_OPEN_UDP, send_req("SETUP rtsp://x/1 RTSP/1.0\r\nCSeq: 3\r\n\r\n"));
    TEST_ASSERT_EQUAL_UINT16(0, s_s.client_control_port);
}

void test_reannounce_while_playing(void)
{
    announce_ok();
    send_req(SETUP_REQ);
    send_req(RECORD_REQ);
    char req[2048];
    announce_req(req, sizeof(req), FMTP_OK, true);
    TEST_ASSERT_EQUAL_UINT32(RAOP_ACT_END, send_req(req));
    TEST_ASSERT_EQUAL_INT(200, code());
    TEST_ASSERT_EQUAL_INT(RAOP_ANNOUNCED, s_s.state);
}

/* 검토 지적 2: ANNOUNCE 뒤에 알람 회차가 시작되면 SETUP·RECORD도 거절 */
void test_setup_record_while_alarm(void)
{
    announce_ok();
    s_env.alarm_busy = true;
    TEST_ASSERT_EQUAL_UINT32(0, send_req(SETUP_REQ));
    TEST_ASSERT_EQUAL_INT(453, code());
    s_env.alarm_busy = false;
    send_req(SETUP_REQ);
    s_env.alarm_busy = true;
    TEST_ASSERT_EQUAL_UINT32(0, send_req(RECORD_REQ));
    TEST_ASSERT_EQUAL_INT(453, code());
    TEST_ASSERT_EQUAL_INT(RAOP_READY, s_s.state);
}

/* 검토 지적 1: RECORD·FLUSH의 RTP-Info seq가 시작점이 된다 */
void test_rtp_info_start_seq(void)
{
    announce_ok();
    send_req(SETUP_REQ);
    send_req(RECORD_REQ);   /* RTP-Info: seq=100;rtptime=0 */
    TEST_ASSERT_TRUE(s_s.has_start_seq);
    TEST_ASSERT_EQUAL_UINT16(100, s_s.start_seq);
    send_req("FLUSH rtsp://x/1 RTSP/1.0\r\nCSeq: 7\r\nRTP-Info: rtptime=5;seq=65535\r\n\r\n");
    TEST_ASSERT_TRUE(s_s.has_start_seq);
    TEST_ASSERT_EQUAL_UINT16(65535, s_s.start_seq);
    send_req("FLUSH rtsp://x/1 RTSP/1.0\r\nCSeq: 8\r\n\r\n");
    TEST_ASSERT_FALSE(s_s.has_start_seq);
    send_req("FLUSH rtsp://x/1 RTSP/1.0\r\nCSeq: 9\r\nRTP-Info: seq=;rtptime=1\r\n\r\n");
    TEST_ASSERT_FALSE(s_s.has_start_seq);
}

void test_unknown_method(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, send_req("POST /fp-setup RTSP/1.0\r\nCSeq: 2\r\n\r\n"));
    TEST_ASSERT_EQUAL_INT(501, code());
}

void test_missing_cseq(void)
{
    send_req("OPTIONS * RTSP/1.0\r\n\r\n");
    TEST_ASSERT_EQUAL_INT(400, code());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_options_challenge_response);
    RUN_TEST(test_options_challenge_ipv6);
    RUN_TEST(test_options_without_challenge);
    RUN_TEST(test_options_bad_challenge_no_header);
    RUN_TEST(test_full_session_flow);
    RUN_TEST(test_set_parameter_metadata_ignored);
    RUN_TEST(test_announce_unencrypted);
    RUN_TEST(test_announce_while_alarm);
    RUN_TEST(test_announce_disabled);
    RUN_TEST(test_announce_unsupported);
    RUN_TEST(test_announce_bad_sdp);
    RUN_TEST(test_announce_key_fail);
    RUN_TEST(test_setup_before_announce);
    RUN_TEST(test_record_before_setup);
    RUN_TEST(test_setup_without_transport);
    RUN_TEST(test_reannounce_while_playing);
    RUN_TEST(test_setup_record_while_alarm);
    RUN_TEST(test_rtp_info_start_seq);
    RUN_TEST(test_unknown_method);
    RUN_TEST(test_missing_cseq);
    return UNITY_END();
}

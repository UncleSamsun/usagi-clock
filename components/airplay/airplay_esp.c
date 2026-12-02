#include "airplay.h"

#include <stdio.h>
#include <string.h>

#include "alac_dec_esp.h"
#include "audio.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "mdns.h"
#include "raop_crypto_esp.h"
#include "raop_jitter.h"
#include "raop_pcm.h"
#include "raop_rtp.h"
#include "raop_session.h"
#include "rtsp_msg.h"

static const char *TAG = "airplay";

#define RTSP_PORT      5000
#define UDP_BASE_PORT  6000
#define RX_BUF         4096
#define TX_BUF         2048
#define TICK_MS        200
#define IDLE_MS        10000              /* 10초 넘게 소리 패킷이 없으면 "쉬는 중"(설계 4.2) */
#define LATE_RUN_MAX   64                 /* 재생 전 늦은 패킷이 연달아 이만큼 오면 시작점을 버리고 다시 */
#define STATS_US       (10 * 1000000LL)
#define RESEND_MAX_GAP 128                 /* 이보다 큰 구멍은 재전송을 청하지 않는다 */
#define RTSP_STACK     8192
#define UDP_STACK      6144
#define RTSP_PRIO      5
#define UDP_PRIO       6                   /* 오디오 작업(10)보다 낮게 */

enum { SOCK_DATA = 0, SOCK_CONTROL, SOCK_TIMING, SOCK_N };

static airplay_hooks_t s_hooks;
static SemaphoreHandle_t s_lock;           /* 지터 버퍼와 s_st */
/* 큰 버퍼는 PSRAM에 둔다(EXT_RAM_BSS_ATTR): 내부 RAM은 Wi-Fi·LVGL·오디오가 쓴다 */
EXT_RAM_BSS_ATTR static raop_jitter_t s_jit;
static uint8_t s_mac[6];

/* 스트림 상태: RTSP 작업이 쓰고 UDP·오디오 작업이 읽는다(s_lock 안) */
static struct {
    bool     on;                           /* SETUP 이후 패킷을 받는다 */
    bool     encrypted;
    bool     key_new;                      /* UDP 작업이 AES 키를 다시 넣어야 함 */
    bool     cookie_new;                   /* 오디오 작업이 ALAC 해독기를 다시 열어야 함 */
    uint8_t  key[16], iv[16], cookie[24];
    uint8_t  volume;
    struct sockaddr_in6 peer_ctrl;         /* 재전송 요청을 보낼 곳 */
    bool     playing;                      /* 오디오 작업: 2초가 쌓여 내보내는 중 */
} s_st;

static volatile bool s_enabled = true;
static volatile bool s_preempted;
static volatile bool s_active;
static volatile bool s_mdns_dirty = true;
static volatile uint32_t s_last_pkt_ms;   /* 32비트 틱(ms): 작업 사이에서 찢어지지 않게 */
static uint32_t s_late_run;                /* UDP 작업만 */
static bool s_recording;                   /* RTSP 작업: RECORD 이후 */
static char s_nick[32] = "usagi";
static bool s_mdns_added;

static int s_udp[SOCK_N] = { -1, -1, -1 };
static uint16_t s_udp_port[SOCK_N];

static wifi_ps_type_t s_saved_ps;
static bool s_ps_off;

static uint32_t s_n_packets, s_n_missing, s_n_resend_req, s_n_late, s_n_decode_fail;

static void lock(void) { xSemaphoreTake(s_lock, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(s_lock); }

/* ===== Wi-Fi 절전 (RTSP 작업에서만) ===== */

static void power_save_off(void)
{
    if (!s_ps_off && esp_wifi_get_ps(&s_saved_ps) == ESP_OK && esp_wifi_set_ps(WIFI_PS_NONE) == ESP_OK) {
        s_ps_off = true;
        ESP_LOGI(TAG, "wifi power save off");
    }
}

static void power_save_restore(void)
{
    if (s_ps_off) {
        esp_wifi_set_ps(s_saved_ps);
        s_ps_off = false;
        ESP_LOGI(TAG, "wifi power save restored");
    }
}

/* ===== mDNS (RTSP 작업에서만) ===== */

static void mdns_update(void)
{
    if (!s_enabled) {
        if (s_mdns_added) {
            mdns_service_remove("_raop", "_tcp");
            s_mdns_added = false;
            ESP_LOGI(TAG, "mdns: removed");
        }
        return;
    }
    char instance[80];
    lock();
    snprintf(instance, sizeof(instance), "%02X%02X%02X%02X%02X%02X@치이카와치 (%s)",
             s_mac[0], s_mac[1], s_mac[2], s_mac[3], s_mac[4], s_mac[5], s_nick);
    unlock();
    if (s_mdns_added) {
        mdns_service_instance_name_set("_raop", "_tcp", instance);
        return;
    }
    /* 처리하는 것만 광고한다: ALAC만(cn=1), 암호 있음·없음 둘 다(et=0,1), 메타데이터 없음(설계 4.1) */
    mdns_txt_item_t txt[] = {
        { "txtvers", "1" }, { "ch", "2" },     { "cn", "1" },      { "et", "0,1" },
        { "pw", "false" },  { "sr", "44100" }, { "ss", "16" },     { "tp", "UDP" },
        { "vn", "3" },      { "vs", "130.14" }, { "am", "Chiikawatch" }, { "da", "true" },
        { "sf", "0x4" },
    };
    if (mdns_service_add(instance, "_raop", "_tcp", RTSP_PORT, txt, sizeof(txt) / sizeof(txt[0])) == ESP_OK) {
        s_mdns_added = true;
        ESP_LOGI(TAG, "mdns: %s._raop._tcp port %d", instance, RTSP_PORT);
    } else {
        ESP_LOGW(TAG, "mdns: add failed, retry later");
        s_mdns_dirty = true;
    }
}

/* ===== 세션 시작·끝 (RTSP 작업에서만) ===== */

static void end_stream(void)
{
    lock();
    s_st.on = false;
    s_st.playing = false;
    raop_jitter_flush(&s_jit);
    unlock();
    s_recording = false;
    s_active = false;
    power_save_restore();
}

static uint32_t now_ms(void) { return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS); }

/* RECORD·FLUSH의 RTP-Info seq부터 받는다. 없으면 다음에 온 패킷부터(검토 지적 1). s_lock 안에서 */
static void start_at(const raop_session_t *sess)
{
    if (sess->has_start_seq) {
        raop_jitter_anchor(&s_jit, sess->start_seq);
    } else {
        raop_jitter_flush(&s_jit);
    }
    s_late_run = 0;
}

static void apply_actions(uint32_t act, const raop_session_t *sess, const struct sockaddr_in6 *peer)
{
    if (act & RAOP_ACT_END) {
        end_stream();
    }
    if (act & RAOP_ACT_OPEN_UDP) {
        lock();
        raop_jitter_flush(&s_jit);
        s_st.encrypted = sess->encrypted;
        memcpy(s_st.key, sess->key, 16);
        memcpy(s_st.iv, sess->iv, 16);
        memcpy(s_st.cookie, sess->cookie, 24);
        s_st.key_new = sess->encrypted;
        s_st.cookie_new = true;
        s_st.volume = sess->volume;
        s_st.peer_ctrl = *peer;
        s_st.peer_ctrl.sin6_port = htons(sess->client_control_port);
        s_st.playing = false;
        s_st.on = true;
        unlock();
    }
    if (act & RAOP_ACT_START) {
        s_recording = true;
        s_last_pkt_ms = now_ms();
        lock();
        start_at(sess);
        unlock();
        audio_cmd_t cmd = { .op = AUDIO_OP_STREAM };
        audio_post(&cmd);
        power_save_off();
        s_active = true;
        ESP_LOGI(TAG, "record");
    }
    if (act & RAOP_ACT_FLUSH) {
        lock();
        start_at(sess);
        s_st.playing = false;
        unlock();
    }
    if (act & RAOP_ACT_VOLUME) {
        lock();
        s_st.volume = sess->volume;
        unlock();
    }
}

/* ===== RTSP 작업 ===== */

static bool send_all(int fd, const char *p, size_t n)
{
    while (n > 0) {
        int w = send(fd, p, n, 0);
        if (w <= 0) {
            return false;
        }
        p += w;
        n -= (size_t)w;
    }
    return true;
}

/* 받은 소켓의 내 주소: IPv4(매핑 주소 포함)면 4바이트, 아니면 16바이트 */
static void local_addr(int fd, raop_env_t *env)
{
    struct sockaddr_in6 a;
    socklen_t len = sizeof(a);
    env->ip_len = 4;
    memset(env->ip, 0, sizeof(env->ip));
    if (getsockname(fd, (struct sockaddr *)&a, &len) != 0) {
        return;
    }
    if (a.sin6_family == AF_INET) {
        memcpy(env->ip, &((struct sockaddr_in *)&a)->sin_addr, 4);
        return;
    }
    const uint8_t *b = (const uint8_t *)&a.sin6_addr;
    static const uint8_t v4mapped[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF };
    if (memcmp(b, v4mapped, 12) == 0) {
        memcpy(env->ip, b + 12, 4);
    } else {
        memcpy(env->ip, b, 16);
        env->ip_len = 16;
    }
}

static void close_conn(int *conn)
{
    if (*conn >= 0) {
        close(*conn);
        *conn = -1;
    }
}

static void log_stats(void)
{
    lock();
    uint16_t span = raop_jitter_span(&s_jit);
    bool playing = s_st.playing;
    unlock();
    ESP_LOGI(TAG, "stats: span %u, playing %d, packets %lu, missing %lu, resend req %lu, late %lu, decode fail %lu",
             span, playing, (unsigned long)s_n_packets, (unsigned long)s_n_missing, (unsigned long)s_n_resend_req,
             (unsigned long)s_n_late, (unsigned long)s_n_decode_fail);
}

static void rtsp_task(void *arg)
{
    (void)arg;
    EXT_RAM_BSS_ATTR static char rx[RX_BUF + 1];
    EXT_RAM_BSS_ATTR static char tx[TX_BUF];
    EXT_RAM_BSS_ATTR static raop_session_t sess;
    size_t rx_len = 0;
    int conn = -1;
    struct sockaddr_in6 peer = { 0 };
    raop_env_t env = { 0 };
    int64_t last_stats = 0;

    /* IPv6 소켓을 [::]에 묶으면 IPv4 접속도 받는다(매핑 주소). 펌웨어는 IPv6가 켜져 있다 */
    int ls = socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in6 addr = { .sin6_family = AF_INET6, .sin6_port = htons(RTSP_PORT) };
    if (ls < 0 || bind(ls, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(ls, 1) != 0) {
        ESP_LOGE(TAG, "rtsp listen failed");
        vTaskDelete(NULL);
        return;
    }

    for (;;) {
        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(ls, &rd);
        int maxfd = ls;
        if (conn >= 0) {
            FD_SET(conn, &rd);
            maxfd = conn > ls ? conn : ls;
        }
        struct timeval tv = { .tv_sec = 0, .tv_usec = TICK_MS * 1000 };
        int ready = select(maxfd + 1, &rd, NULL, NULL, &tv);

        if (ready > 0 && FD_ISSET(ls, &rd)) {
            socklen_t plen = sizeof(peer);
            int c = accept(ls, (struct sockaddr *)&peer, &plen);
            if (c >= 0) {
                if (conn >= 0) {   /* 새 연결이 기존 연결을 대신한다(아이폰끼리 바꿔 탈 때) */
                    end_stream();
                    close_conn(&conn);
                }
                conn = c;
                /* 아이폰이 연결을 닫지 않고 Wi-Fi에서 사라져도 1분 안에 끊는다(검토 지적 5) */
                int on = 1, idle = 30, intvl = 5, cnt = 6;
                setsockopt(conn, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof(on));
                setsockopt(conn, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
                setsockopt(conn, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof(intvl));
                setsockopt(conn, IPPROTO_TCP, TCP_KEEPCNT, &cnt, sizeof(cnt));
                rx_len = 0;
                raop_session_init(&sess);
                local_addr(conn, &env);
                memcpy(env.mac, s_mac, 6);
                env.server_port = s_udp_port[SOCK_DATA];
                env.control_port = s_udp_port[SOCK_CONTROL];
                env.timing_port = s_udp_port[SOCK_TIMING];
                ESP_LOGI(TAG, "connection (local ip len %u)", env.ip_len);
            }
        }

        if (ready > 0 && conn >= 0 && FD_ISSET(conn, &rd)) {
            int n = recv(conn, rx + rx_len, RX_BUF - rx_len, 0);
            if (n <= 0) {
                ESP_LOGI(TAG, "connection closed");
                end_stream();
                close_conn(&conn);
            } else {
                rx_len += (size_t)n;
                bool close_after = false;
                for (;;) {
                    rtsp_req_t req;
                    int used = rtsp_parse(rx, rx_len, &req);
                    if (used == 0) {
                        if (rx_len >= RX_BUF) {
                            used = -1;   /* 요청 하나가 버퍼보다 크다 */
                        } else {
                            break;
                        }
                    }
                    if (used < 0) {
                        ESP_LOGW(TAG, "bad rtsp request");
                        close_after = true;
                        break;
                    }
                    env.enabled = s_enabled;
                    env.alarm_busy = s_hooks.alarm_busy != NULL && s_hooks.alarm_busy();
                    size_t out_len = 0;
                    uint32_t act = raop_session_handle(&sess, &req, &env, &raop_crypto, tx, sizeof(tx), &out_len);
                    ESP_LOGD(TAG, "%s -> %.12s", req.method, tx + 9);
                    if (out_len > 0 && !send_all(conn, tx, out_len)) {
                        close_after = true;
                    }
                    apply_actions(act, &sess, &peer);
                    memmove(rx, rx + used, rx_len - (size_t)used);
                    rx_len -= (size_t)used;
                    if (act & RAOP_ACT_CLOSE) {
                        close_after = true;
                    }
                    if (close_after) {
                        break;
                    }
                }
                if (close_after) {
                    end_stream();
                    close_conn(&conn);
                }
            }
        }

        /* 주기 일: 밀려남·꺼짐, 쉬는 중, mDNS, 통계 */
        if (s_preempted) {
            s_preempted = false;
            if (conn >= 0) {
                ESP_LOGI(TAG, "preempted by alarm sound: closing");
                end_stream();
                close_conn(&conn);
            }
        }
        if (!s_enabled && conn >= 0) {
            end_stream();
            close_conn(&conn);
        }
        int64_t now = esp_timer_get_time();
        if (s_recording) {
            bool idle = (uint32_t)(now_ms() - s_last_pkt_ms) > IDLE_MS;
            if (idle && s_active) {
                s_active = false;
                power_save_restore();
                ESP_LOGI(TAG, "resting (no audio for 10 s)");
            } else if (!idle && !s_active) {
                s_active = true;
                power_save_off();
            }
        }
        if (s_mdns_dirty) {
            s_mdns_dirty = false;
            mdns_update();
        }
        if (s_recording && now - last_stats > STATS_US) {
            last_stats = now;
            log_stats();
        }
    }
}

/* ===== UDP 작업 ===== */

static void handle_audio(const rtp_pkt_t *p, bool resent, const struct sockaddr_in6 *from)
{
    EXT_RAM_BSS_ATTR static uint8_t payload[RAOP_JIT_SLOT_BYTES];
    if (p->payload_len > sizeof(payload)) {
        return;
    }
    memcpy(payload, p->payload, p->payload_len);

    lock();
    bool on = s_st.on, enc = s_st.encrypted, key_new = s_st.key_new;
    uint8_t key[16], iv[16];
    memcpy(key, s_st.key, 16);
    memcpy(iv, s_st.iv, 16);
    s_st.key_new = false;
    struct sockaddr_in6 ctrl = s_st.peer_ctrl;
    unlock();
    /* 이 세션의 아이폰이 보낸 것만(바꿔 탄 다른 아이폰의 남은 패킷·엉뚱한 패킷은 버림, 검토 지적 1) */
    if (!on || memcmp(&from->sin6_addr, &ctrl.sin6_addr, sizeof(ctrl.sin6_addr)) != 0) {
        return;
    }
    if (key_new) {
        raop_crypto_set_aes_key(key);
    }
    if (enc) {
        raop_crypto_decrypt_packet(iv, payload, p->payload_len);
    }

    uint16_t gap_first = 0, gap_count = 0;
    lock();
    jit_put_t r = raop_jitter_put(&s_jit, p->seq, payload, p->payload_len, &gap_first, &gap_count);
    /* 안전망: 재생 전에 늦은 패킷만 연달아 오면 시작점이 틀린 것이다. 비우고 다음 패킷부터 */
    s_late_run = (r == JIT_LATE && !s_st.playing) ? s_late_run + 1 : 0;
    if (s_late_run >= LATE_RUN_MAX) {
        raop_jitter_flush(&s_jit);
        s_late_run = 0;
        ESP_LOGW(TAG, "start point looked wrong: re-anchoring");
    }
    unlock();
    s_last_pkt_ms = now_ms();
    s_n_packets++;
    if (r == JIT_LATE) {
        s_n_late++;
    }
    if (!resent && gap_count > 0 && gap_count <= RESEND_MAX_GAP && ctrl.sin6_port != 0) {
        static uint16_t req_seq;
        uint8_t req[8];
        raop_rtp_resend_req(req, req_seq++, gap_first, gap_count);
        sendto(s_udp[SOCK_CONTROL], req, sizeof(req), 0, (struct sockaddr *)&ctrl, sizeof(ctrl));
        s_n_resend_req++;
    }
}

static void udp_task(void *arg)
{
    (void)arg;
    EXT_RAM_BSS_ATTR static uint8_t buf[2048];
    for (;;) {
        fd_set rd;
        FD_ZERO(&rd);
        int maxfd = -1;
        for (int i = 0; i < SOCK_N; i++) {
            FD_SET(s_udp[i], &rd);
            if (s_udp[i] > maxfd) {
                maxfd = s_udp[i];
            }
        }
        struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
        if (select(maxfd + 1, &rd, NULL, NULL, &tv) <= 0) {
            continue;
        }
        for (int i = 0; i < SOCK_N; i++) {
            if (!FD_ISSET(s_udp[i], &rd)) {
                continue;
            }
            struct sockaddr_in6 from = { 0 };
            socklen_t flen = sizeof(from);
            int n = recvfrom(s_udp[i], buf, sizeof(buf), 0, (struct sockaddr *)&from, &flen);
            if (n <= 0 || i == SOCK_TIMING) {
                continue;   /* 타이밍은 받아서 버린다(정확한 동기화는 비목표) */
            }
            rtp_pkt_t p;
            rtp_kind_t k = raop_rtp_parse(buf, (size_t)n, &p);
            if (k == RTP_AUDIO || k == RTP_RESENT_AUDIO) {
                handle_audio(&p, k == RTP_RESENT_AUDIO, &from);
            }
        }
    }
}

/* 연속된 포트 3개를 연다(6000부터, 안 되면 3씩 올려 본다) */
static esp_err_t open_udp(void)
{
    for (uint16_t base = UDP_BASE_PORT; base < UDP_BASE_PORT + 60; base += SOCK_N) {
        bool ok = true;
        for (int i = 0; i < SOCK_N && ok; i++) {
            s_udp[i] = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
            struct sockaddr_in6 a = { .sin6_family = AF_INET6, .sin6_port = htons((uint16_t)(base + i)) };
            ok = s_udp[i] >= 0 && bind(s_udp[i], (struct sockaddr *)&a, sizeof(a)) == 0;
            s_udp_port[i] = (uint16_t)(base + i);
        }
        if (ok) {
            return ESP_OK;
        }
        for (int i = 0; i < SOCK_N; i++) {
            if (s_udp[i] >= 0) {
                close(s_udp[i]);
                s_udp[i] = -1;
            }
        }
    }
    return ESP_FAIL;
}

/* ===== 오디오 작업 쪽: 스트림 소스 ===== */

EXT_RAM_BSS_ATTR static int16_t s_stereo[RAOP_FRAMES_PER_PACKET * 2];
EXT_RAM_BSS_ATTR static int16_t s_mono[RAOP_FRAMES_PER_PACKET + 1];
static size_t s_mono_pos, s_mono_len;
EXT_RAM_BSS_ATTR static uint8_t s_pkt[RAOP_JIT_SLOT_BYTES];

/* 다음 패킷 하나를 s_mono에 채운다. 버퍼가 비었으면 false(다시 쌓을 때까지 무음) */
static bool next_packet(void)
{
    size_t len = 0;
    lock();
    jit_get_t g = raop_jitter_get(&s_jit, s_pkt, sizeof(s_pkt), &len);
    if (g == JIT_EMPTY) {
        s_st.playing = false;
    }
    unlock();
    s_mono_pos = 0;
    s_mono_len = RAOP_FRAMES_PER_PACKET;
    if (g == JIT_EMPTY) {
        s_mono_len = 0;
        return false;
    }
    size_t frames = g == JIT_GOT ? alac_dec_decode(s_pkt, len, s_stereo, RAOP_FRAMES_PER_PACKET) : 0;
    if (frames == 0) {
        if (g == JIT_GOT) {
            s_n_decode_fail++;
        } else {
            s_n_missing++;
        }
        memset(s_mono, 0, RAOP_FRAMES_PER_PACKET * sizeof(int16_t));
        return true;
    }
    raop_pcm_to_mono(s_stereo, frames, s_mono);
    s_mono_len = frames;
    return true;
}

static size_t stream_read(int16_t *out, size_t n)
{
    lock();
    bool on = s_st.on, cookie_new = s_st.cookie_new;
    uint8_t cookie[24], volume = s_st.volume;
    memcpy(cookie, s_st.cookie, 24);
    s_st.cookie_new = false;
    if (on && !s_st.playing && raop_jitter_span(&s_jit) >= RAOP_START_PACKETS) {
        s_st.playing = true;
        s_mono_pos = s_mono_len = 0;
    }
    bool playing = s_st.playing;
    int32_t fill = (int32_t)raop_jitter_span(&s_jit) * RAOP_FRAMES_PER_PACKET;
    unlock();

    if (!on) {
        return 0;   /* 세션이 끝났다: 오디오 작업은 조용히로 */
    }
    if (cookie_new) {
        alac_dec_open(cookie);
    }
    size_t done = 0;
    if (playing) {
        /* 시계 오차 보정(설계 4.3): 1프레임 건너뛰거나 한 번 더 */
        int adj = raop_drift_adjust(fill + (int32_t)(s_mono_len - s_mono_pos));
        if (adj < 0 && s_mono_pos < s_mono_len) {
            s_mono_pos++;
        } else if (adj > 0 && s_mono_pos > 0) {
            s_mono_pos--;
        }
        while (done < n) {
            if (s_mono_pos >= s_mono_len && !next_packet()) {
                break;
            }
            size_t take = s_mono_len - s_mono_pos;
            if (take > n - done) {
                take = n - done;
            }
            memcpy(out + done, s_mono + s_mono_pos, take * sizeof(int16_t));
            s_mono_pos += take;
            done += take;
        }
    }
    if (done < n) {
        memset(out + done, 0, (n - done) * sizeof(int16_t));   /* 쌓는 중·멈춤·바닥: 무음 */
    }
    audio_apply_volume(out, n, volume);
    return n;
}

static void stream_preempted(void)
{
    s_preempted = true;   /* RTSP 작업이 다음 주기에 연결을 닫는다 */
}

/* ===== 공개 API ===== */

esp_err_t airplay_start(const airplay_hooks_t *hooks)
{
    s_hooks = *hooks;
    s_lock = xSemaphoreCreateMutex();
    uint8_t *mem = heap_caps_malloc((size_t)RAOP_JIT_SLOTS * RAOP_JIT_SLOT_BYTES, MALLOC_CAP_SPIRAM);
    if (s_lock == NULL || mem == NULL) {
        ESP_LOGE(TAG, "no memory for jitter buffer");
        return ESP_ERR_NO_MEM;
    }
    raop_jitter_init(&s_jit, mem);
    s_st.volume = RAOP_VOLUME_DEFAULT;
    esp_read_mac(s_mac, ESP_MAC_WIFI_STA);

    if (raop_crypto_init() != ESP_OK) {
        ESP_LOGE(TAG, "crypto init failed");
        return ESP_FAIL;
    }
    if (open_udp() != ESP_OK) {
        ESP_LOGE(TAG, "udp ports failed");
        return ESP_FAIL;
    }
    static const audio_stream_src_t src = { .read = stream_read, .preempted = stream_preempted };
    audio_set_stream_source(&src);

    if (xTaskCreate(udp_task, "airplay_udp", UDP_STACK, NULL, UDP_PRIO, NULL) != pdPASS ||
        xTaskCreate(rtsp_task, "airplay_rtsp", RTSP_STACK, NULL, RTSP_PRIO, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "started: rtsp %d, udp %u/%u/%u", RTSP_PORT, s_udp_port[0], s_udp_port[1], s_udp_port[2]);
    return ESP_OK;
}

void airplay_set_enabled(bool on)
{
    if (s_enabled != on) {
        s_enabled = on;
        s_mdns_dirty = true;
    }
}

void airplay_set_name(const char *nick)
{
    if (s_lock == NULL || nick == NULL) {
        return;
    }
    lock();
    bool changed = strncmp(s_nick, nick, sizeof(s_nick)) != 0;
    snprintf(s_nick, sizeof(s_nick), "%s", nick);
    unlock();
    if (changed) {
        s_mdns_dirty = true;
    }
}

bool airplay_active(void)
{
    return s_active;
}

void airplay_print_status(void)
{
    printf("airplay: %s, mdns %s, session %s, active %d, power save %s\n", s_enabled ? "on" : "off",
           s_mdns_added ? "advertised" : "-", s_recording ? "recording" : "-", s_active, s_ps_off ? "off" : "normal");
    if (s_lock != NULL) {
        log_stats();
    }
}

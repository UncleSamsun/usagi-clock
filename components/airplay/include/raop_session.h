#ifndef RAOP_SESSION_H
#define RAOP_SESSION_H

/*
 * RAOP 세션(순수 C): RTSP 요청 하나 → 응답 문자열과 할 일 비트.
 * 소켓과 암호는 모른다. 암호는 함수 포인터(raop_crypto_t)로 받아 PC 테스트에서는 가짜로 바꿔 끼운다.
 *
 * | 요청          | 조건                    | 응답 | 할 일          | 상태 |
 * |---------------|-------------------------|------|----------------|------|
 * | OPTIONS       |                         | 200 (+Apple-Response) |   | 그대로 |
 * | ANNOUNCE      | AirPlay 꺼짐            | 403  |                | 그대로 |
 * | ANNOUNCE      | 알람 회차 중            | 453  |                | 그대로 |
 * | ANNOUNCE      | SDP 오류·키 풀기 실패   | 400  |                | 그대로 |
 * | ANNOUNCE      | ALAC 44.1k/16/2 아님    | 415  |                | 그대로 |
 * | ANNOUNCE      | 성공                    | 200  | 재생 중이었으면 END | ANNOUNCED |
 * | SETUP·RECORD  | 알람 회차 중            | 453  |                | 그대로 |
 * | SETUP         | ANNOUNCED 아님          | 455  |                | 그대로 |
 * | SETUP         |                         | 200  | OPEN_UDP       | READY |
 * | RECORD        | READY·PLAYING 아님      | 455  |                | 그대로 |
 * | RECORD        |                         | 200  | START          | PLAYING |
 * | SET_PARAMETER | volume: 있음            | 200  | VOLUME         | 그대로 |
 * | FLUSH         |                         | 200  | FLUSH          | 그대로 |
 * | TEARDOWN      |                         | 200  | END, CLOSE     | IDLE |
 * | 그 밖         |                         | 501  |                | 그대로 |
 * CSeq가 없으면 400. RECORD·FLUSH의 "RTP-Info: seq=N"은 start_seq로 남긴다.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rtsp_msg.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    /* msg(len ≤ 38)를 PKCS#1 v1.5로 서명(해시 없음). 서명 길이, 실패 0 */
    size_t (*sign)(void *ctx, const uint8_t *msg, size_t len, uint8_t *out, size_t cap);
    /* rsaaeskey를 RSA OAEP(SHA-1)로 풀어 16바이트. 실패 false */
    bool   (*decrypt_key)(void *ctx, const uint8_t *in, size_t len, uint8_t key[16]);
    void   *ctx;
} raop_crypto_t;

typedef struct {
    bool     enabled;
    bool     alarm_busy;
    uint8_t  ip[16];
    uint8_t  ip_len;                 /* 이 연결의 내 주소: IPv4면 4, IPv6면 16 */
    uint8_t  mac[6];                 /* Wi-Fi STA MAC */
    uint16_t server_port, control_port, timing_port;   /* 미리 열어 둔 UDP 포트 */
} raop_env_t;

typedef enum { RAOP_IDLE = 0, RAOP_ANNOUNCED, RAOP_READY, RAOP_PLAYING } raop_state_t;

enum {
    RAOP_ACT_OPEN_UDP = 1 << 0,   /* SETUP: 열어 둔 UDP 포트로 받기 시작 */
    RAOP_ACT_START    = 1 << 1,   /* RECORD: 오디오에 STREAM */
    RAOP_ACT_FLUSH    = 1 << 2,   /* 버퍼 비우기 */
    RAOP_ACT_VOLUME   = 1 << 3,   /* volume 바뀜 */
    RAOP_ACT_END      = 1 << 4,   /* 세션 끝(UDP 닫기, 버퍼 비우기) */
    RAOP_ACT_CLOSE    = 1 << 5,   /* 응답을 보낸 뒤 TCP 닫기 */
};

typedef struct {
    raop_state_t state;
    bool         encrypted;
    uint8_t      key[16];
    uint8_t      iv[16];
    uint8_t      cookie[24];          /* ALAC 해독기 설정 */
    uint16_t     client_control_port; /* 재전송 요청을 보낼 아이폰 쪽 포트 */
    uint8_t      volume;              /* 0..100, 처음 RAOP_VOLUME_DEFAULT */
    bool         has_start_seq;       /* RECORD·FLUSH에 RTP-Info: seq=가 있었는지 */
    uint16_t     start_seq;           /* 그 번호부터 받는다(그 전 번호는 버림) */
} raop_session_t;

void     raop_session_init(raop_session_t *s);
/* 요청 하나를 처리해 응답을 out에 쓰고(*out_len) 할 일 비트를 돌려준다 */
uint32_t raop_session_handle(raop_session_t *s, const rtsp_req_t *req, const raop_env_t *env,
                             const raop_crypto_t *c, char *out, size_t cap, size_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* RAOP_SESSION_H */

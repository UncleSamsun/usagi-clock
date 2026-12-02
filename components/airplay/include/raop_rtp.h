#ifndef RAOP_RTP_H
#define RAOP_RTP_H

/*
 * RAOP RTP 패킷(순수 C). 둘째 바이트의 마커 비트(0x80)는 지우고 본다.
 *   0x60 소리(헤더 12바이트: 0x80, 종류, 순서 번호 BE16, 타임스탬프 BE32, SSRC 4)
 *   0x56 재전송된 소리(제어 포트, 앞 4바이트 뒤에 소리 패킷 그대로)
 *   0x54 동기화(제어 포트)
 */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { RTP_AUDIO = 0, RTP_RESENT_AUDIO, RTP_SYNC, RTP_OTHER, RTP_BAD } rtp_kind_t;

typedef struct {
    rtp_kind_t     kind;
    uint16_t       seq;
    uint32_t       timestamp;
    const uint8_t *payload;      /* 소리일 때만 */
    size_t         payload_len;
} rtp_pkt_t;

rtp_kind_t raop_rtp_parse(const uint8_t *buf, size_t len, rtp_pkt_t *out);
/* 재전송 요청: 0x80 0xD5 req_seq first count (모두 BE16). 항상 8 */
size_t     raop_rtp_resend_req(uint8_t out[8], uint16_t req_seq, uint16_t first, uint16_t count);

#ifdef __cplusplus
}
#endif

#endif /* RAOP_RTP_H */

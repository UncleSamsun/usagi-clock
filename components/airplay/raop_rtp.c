#include "raop_rtp.h"

#include <string.h>

#define RTP_HEADER 12

static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static rtp_kind_t parse_audio(const uint8_t *buf, size_t len, rtp_pkt_t *out)
{
    if (len < RTP_HEADER || (buf[1] & 0x7F) != 0x60) {
        return RTP_BAD;
    }
    out->seq = be16(buf + 2);
    out->timestamp = be32(buf + 4);
    out->payload = buf + RTP_HEADER;
    out->payload_len = len - RTP_HEADER;
    return RTP_AUDIO;
}

rtp_kind_t raop_rtp_parse(const uint8_t *buf, size_t len, rtp_pkt_t *out)
{
    memset(out, 0, sizeof(*out));
    if (len < RTP_HEADER) {
        out->kind = RTP_BAD;
        return RTP_BAD;
    }
    switch (buf[1] & 0x7F) {
    case 0x60:
        out->kind = parse_audio(buf, len, out);
        break;
    case 0x56:
        out->kind = parse_audio(buf + 4, len - 4, out) == RTP_AUDIO ? RTP_RESENT_AUDIO : RTP_BAD;
        break;
    case 0x54:
        out->kind = RTP_SYNC;
        break;
    default:
        out->kind = RTP_OTHER;
        break;
    }
    return out->kind;
}

size_t raop_rtp_resend_req(uint8_t out[8], uint16_t req_seq, uint16_t first, uint16_t count)
{
    out[0] = 0x80;
    out[1] = 0xD5;
    out[2] = (uint8_t)(req_seq >> 8);
    out[3] = (uint8_t)req_seq;
    out[4] = (uint8_t)(first >> 8);
    out[5] = (uint8_t)first;
    out[6] = (uint8_t)(count >> 8);
    out[7] = (uint8_t)count;
    return 8;
}

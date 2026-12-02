#ifndef RAOP_SDP_H
#define RAOP_SDP_H

/*
 * ANNOUNCE 본문(SDP) 해석(순수 C).
 *   a=rtpmap:96 AppleLossless
 *   a=fmtp:96 352 0 16 40 10 14 2 255 0 0 44100
 *   a=rsaaeskey:<base64>   (암호 스트림일 때만)
 *   a=aesiv:<base64>
 * 지원하는 것은 352프레임·16비트·2채널·44100Hz ALAC뿐이다(설계 4.2).
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* frameLength compatibleVersion bitDepth pb mb kb numChannels maxRun maxFrameBytes avgBitRate sampleRate */
#define RAOP_FMTP_N 11

typedef struct {
    uint32_t fmtp[RAOP_FMTP_N];
    bool     encrypted;              /* rsaaeskey가 있으면 true */
    uint8_t  aes_key_enc[512];
    size_t   aes_key_enc_len;
    uint8_t  aes_iv[16];
} raop_sdp_t;

typedef enum { RAOP_SDP_OK = 0, RAOP_SDP_BAD, RAOP_SDP_UNSUPPORTED } raop_sdp_result_t;

raop_sdp_result_t raop_sdp_parse(const char *body, size_t len, raop_sdp_t *out);
/* ALACSpecificConfig 24바이트(빅 엔디언). ALAC 해독기의 매직 쿠키 */
void              raop_alac_cookie(const uint32_t fmtp[RAOP_FMTP_N], uint8_t out[24]);

#ifdef __cplusplus
}
#endif

#endif /* RAOP_SDP_H */

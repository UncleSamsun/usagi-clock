#include "raop_sdp.h"

#include <string.h>

#include "raop_b64.h"

/* line이 prefix로 시작하면 그 뒤를 가리킨다 */
static const char *after(const char *line, size_t len, const char *prefix)
{
    size_t n = strlen(prefix);
    return (len >= n && memcmp(line, prefix, n) == 0) ? line + n : NULL;
}

/* "96 352 0 16 ..." → 첫 숫자(96) 뒤 RAOP_FMTP_N개. 정확히 그 개수여야 한다 */
static bool parse_fmtp(const char *p, const char *end, uint32_t out[RAOP_FMTP_N])
{
    size_t count = 0;
    bool skipped_pt = false;
    while (p < end) {
        while (p < end && *p == ' ') {
            p++;
        }
        if (p >= end) {
            break;
        }
        uint64_t v = 0;
        const char *start = p;
        while (p < end && *p >= '0' && *p <= '9') {
            v = v * 10 + (uint64_t)(*p - '0');
            if (v > 0xFFFFFFFFu) {
                return false;
            }
            p++;
        }
        if (p == start || (p < end && *p != ' ')) {
            return false;
        }
        if (!skipped_pt) {
            skipped_pt = true;   /* payload type(96) */
            continue;
        }
        if (count >= RAOP_FMTP_N) {
            return false;
        }
        out[count++] = (uint32_t)v;
    }
    return count == RAOP_FMTP_N;
}

raop_sdp_result_t raop_sdp_parse(const char *body, size_t len, raop_sdp_t *out)
{
    memset(out, 0, sizeof(*out));
    bool have_fmtp = false, have_iv = false, alac = false, other_codec = false;
    const char *p = body, *end = body + len;

    while (p < end) {
        const char *nl = memchr(p, '\n', (size_t)(end - p));
        const char *le = nl != NULL ? nl : end;
        const char *line_end = (le > p && le[-1] == '\r') ? le - 1 : le;
        size_t n = (size_t)(line_end - p);
        const char *v;

        if ((v = after(p, n, "a=rtpmap:")) != NULL) {
            const char *sp = memchr(v, ' ', (size_t)(line_end - v));
            if (sp != NULL && (size_t)(line_end - sp - 1) == 13 && memcmp(sp + 1, "AppleLossless", 13) == 0) {
                alac = true;
            } else {
                other_codec = true;
            }
        } else if ((v = after(p, n, "a=fmtp:")) != NULL) {
            if (!parse_fmtp(v, line_end, out->fmtp)) {
                return RAOP_SDP_BAD;
            }
            have_fmtp = true;
        } else if ((v = after(p, n, "a=rsaaeskey:")) != NULL) {
            out->aes_key_enc_len = raop_b64_decode(v, (size_t)(line_end - v), out->aes_key_enc, sizeof(out->aes_key_enc));
            if (out->aes_key_enc_len == 0) {
                return RAOP_SDP_BAD;
            }
            out->encrypted = true;
        } else if ((v = after(p, n, "a=aesiv:")) != NULL) {
            uint8_t iv[32];
            if (raop_b64_decode(v, (size_t)(line_end - v), iv, sizeof(iv)) != 16) {
                return RAOP_SDP_BAD;
            }
            memcpy(out->aes_iv, iv, 16);
            have_iv = true;
        }
        p = nl != NULL ? nl + 1 : end;
    }

    if (other_codec && !alac) {
        return RAOP_SDP_UNSUPPORTED;
    }
    if (!have_fmtp || !alac || (out->encrypted && !have_iv)) {
        return RAOP_SDP_BAD;
    }
    const uint32_t *f = out->fmtp;
    if (f[0] != 352 || f[2] != 16 || f[6] != 2 || f[10] != 44100) {
        return RAOP_SDP_UNSUPPORTED;
    }
    return RAOP_SDP_OK;
}

static void put_be(uint8_t *p, uint32_t v, int bytes)
{
    for (int i = bytes - 1; i >= 0; i--) {
        p[i] = (uint8_t)(v & 0xFF);
        v >>= 8;
    }
}

void raop_alac_cookie(const uint32_t fmtp[RAOP_FMTP_N], uint8_t out[24])
{
    put_be(out + 0, fmtp[0], 4);    /* frameLength */
    out[4] = (uint8_t)fmtp[1];      /* compatibleVersion */
    out[5] = (uint8_t)fmtp[2];      /* bitDepth */
    out[6] = (uint8_t)fmtp[3];      /* pb */
    out[7] = (uint8_t)fmtp[4];      /* mb */
    out[8] = (uint8_t)fmtp[5];      /* kb */
    out[9] = (uint8_t)fmtp[6];      /* numChannels */
    put_be(out + 10, fmtp[7], 2);   /* maxRun */
    put_be(out + 12, fmtp[8], 4);   /* maxFrameBytes */
    put_be(out + 16, fmtp[9], 4);   /* avgBitRate */
    put_be(out + 20, fmtp[10], 4);  /* sampleRate */
}

#include "raop_b64.h"

static const char ALPHA[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int value_of(char c)
{
    if (c >= 'A' && c <= 'Z') {
        return c - 'A';
    }
    if (c >= 'a' && c <= 'z') {
        return c - 'a' + 26;
    }
    if (c >= '0' && c <= '9') {
        return c - '0' + 52;
    }
    if (c == '+') {
        return 62;
    }
    if (c == '/') {
        return 63;
    }
    return -1;
}

size_t raop_b64_decode(const char *in, size_t in_len, uint8_t *out, size_t cap)
{
    uint32_t acc = 0;
    int bits = 0, chars = 0;
    size_t n = 0;
    bool padding = false;

    for (size_t i = 0; i < in_len; i++) {
        char c = in[i];
        if (c == ' ' || c == '\r' || c == '\n' || c == '\t') {
            continue;
        }
        if (c == '=') {
            padding = true;
            continue;
        }
        int v = value_of(c);
        if (v < 0 || padding) {
            return 0;   /* 잘못된 글자, 또는 '=' 뒤에 글자 */
        }
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        chars++;
        if (bits >= 8) {
            bits -= 8;
            if (n >= cap) {
                return 0;
            }
            out[n++] = (uint8_t)(acc >> bits);
        }
    }
    if (chars % 4 == 1) {
        return 0;   /* 6비트만 남는 길이는 base64가 아니다 */
    }
    return n;
}

size_t raop_b64_encode(const uint8_t *in, size_t n, char *out, size_t cap, bool pad)
{
    size_t full = (n / 3) * 4;
    size_t rem = n % 3;
    size_t need = full + (rem == 0 ? 0 : (pad ? 4 : rem + 1));
    if (need + 1 > cap) {
        if (cap > 0) {
            out[0] = '\0';
        }
        return 0;
    }
    size_t o = 0;
    size_t i = 0;
    for (; i + 3 <= n; i += 3) {
        uint32_t v = ((uint32_t)in[i] << 16) | ((uint32_t)in[i + 1] << 8) | in[i + 2];
        out[o++] = ALPHA[(v >> 18) & 63];
        out[o++] = ALPHA[(v >> 12) & 63];
        out[o++] = ALPHA[(v >> 6) & 63];
        out[o++] = ALPHA[v & 63];
    }
    if (rem > 0) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (rem == 2) {
            v |= (uint32_t)in[i + 1] << 8;
        }
        out[o++] = ALPHA[(v >> 18) & 63];
        out[o++] = ALPHA[(v >> 12) & 63];
        if (rem == 2) {
            out[o++] = ALPHA[(v >> 6) & 63];
        }
        if (pad) {
            out[o++] = '=';
            if (rem == 1) {
                out[o++] = '=';
            }
        }
    }
    out[o] = '\0';
    return o;
}

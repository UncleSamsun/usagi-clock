#include "rtsp_msg.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* buf[0..len)에서 "\r\n"의 위치, 없으면 NULL */
static const char *find_crlf(const char *p, const char *end)
{
    for (; p + 1 < end; p++) {
        if (p[0] == '\r' && p[1] == '\n') {
            return p;
        }
    }
    return NULL;
}

static bool name_eq(const char *a, size_t alen, const char *b)
{
    size_t blen = strlen(b);
    if (alen != blen) {
        return false;
    }
    for (size_t i = 0; i < alen; i++) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) {
            return false;
        }
    }
    return true;
}

/* 0..999999 십진수만. 실패 -1 */
static long parse_num(const char *s, size_t n)
{
    if (n == 0 || n > 6) {
        return -1;
    }
    long v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return -1;
        }
        v = v * 10 + (s[i] - '0');
    }
    return v;
}

/* "METHOD uri RTSP/1.0" */
static bool parse_request_line(const char *p, const char *eol, rtsp_req_t *out)
{
    const char *sp1 = memchr(p, ' ', (size_t)(eol - p));
    if (sp1 == NULL) {
        return false;
    }
    const char *sp2 = memchr(sp1 + 1, ' ', (size_t)(eol - sp1 - 1));
    if (sp2 == NULL) {
        return false;
    }
    size_t mlen = (size_t)(sp1 - p), ulen = (size_t)(sp2 - sp1 - 1), vlen = (size_t)(eol - sp2 - 1);
    if (mlen == 0 || mlen >= sizeof(out->method) || ulen == 0 || ulen >= sizeof(out->uri) ||
        vlen != 8 || memcmp(sp2 + 1, "RTSP/1.0", 8) != 0) {
        return false;
    }
    memcpy(out->method, p, mlen);
    out->method[mlen] = '\0';
    memcpy(out->uri, sp1 + 1, ulen);
    out->uri[ulen] = '\0';
    return true;
}

int rtsp_parse(const char *buf, size_t len, rtsp_req_t *out)
{
    const char *end = buf + len;
    const char *eol = find_crlf(buf, end);
    if (eol == NULL) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    out->cseq = -1;
    if (!parse_request_line(buf, eol, out)) {
        return -1;
    }

    long content_len = 0;
    const char *p = eol + 2;
    for (;;) {
        eol = find_crlf(p, end);
        if (eol == NULL) {
            return 0;   /* 머리가 덜 왔다 */
        }
        if (eol == p) {
            p += 2;     /* 빈 줄: 머리 끝 */
            break;
        }
        const char *colon = memchr(p, ':', (size_t)(eol - p));
        if (colon == NULL || colon == p || out->n_headers >= RTSP_MAX_HEADERS) {
            return -1;
        }
        const char *v = colon + 1;
        while (v < eol && (*v == ' ' || *v == '\t')) {
            v++;
        }
        const char *ve = eol;
        while (ve > v && (ve[-1] == ' ' || ve[-1] == '\t')) {
            ve--;
        }
        rtsp_header_t *h = &out->headers[out->n_headers++];
        h->name = p;
        h->name_len = (size_t)(colon - p);
        h->value = v;
        h->value_len = (size_t)(ve - v);
        if (name_eq(h->name, h->name_len, "CSeq")) {
            long c = parse_num(h->value, h->value_len);
            if (c < 0) {
                return -1;
            }
            out->cseq = (int)c;
        } else if (name_eq(h->name, h->name_len, "Content-Length")) {
            content_len = parse_num(h->value, h->value_len);
            if (content_len < 0) {
                return -1;
            }
        }
        p = eol + 2;
    }

    if ((size_t)(end - p) < (size_t)content_len) {
        return 0;   /* 본문이 덜 왔다 */
    }
    out->body = p;
    out->body_len = (size_t)content_len;
    return (int)(p + content_len - buf);
}

const char *rtsp_header(const rtsp_req_t *r, const char *name, size_t *value_len)
{
    for (size_t i = 0; i < r->n_headers; i++) {
        if (name_eq(r->headers[i].name, r->headers[i].name_len, name)) {
            if (value_len != NULL) {
                *value_len = r->headers[i].value_len;
            }
            return r->headers[i].value;
        }
    }
    return NULL;
}

const char *rtsp_reason(int code)
{
    switch (code) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 415: return "Unsupported Media Type";
    case 453: return "Not Enough Bandwidth";
    case 455: return "Method Not Valid in This State";
    case 501: return "Not Implemented";
    default:  return "Error";
    }
}

size_t rtsp_build_response(char *out, size_t cap, int code, int cseq, const char *extra,
                           const char *body, size_t body_len)
{
    char clen[40] = "";
    if (body_len > 0) {
        snprintf(clen, sizeof(clen), "Content-Length: %u\r\n", (unsigned)body_len);
    }
    int n = snprintf(out, cap, "RTSP/1.0 %d %s\r\nCSeq: %d\r\nServer: Chiikawatch/1.0\r\n%s%s\r\n",
                     code, rtsp_reason(code), cseq, extra != NULL ? extra : "", clen);
    if (n < 0 || (size_t)n + body_len >= cap) {
        if (cap > 0) {
            out[0] = '\0';
        }
        return 0;
    }
    if (body_len > 0) {
        memcpy(out + n, body, body_len);
    }
    out[(size_t)n + body_len] = '\0';
    return (size_t)n + body_len;
}

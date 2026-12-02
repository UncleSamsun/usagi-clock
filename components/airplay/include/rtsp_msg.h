#ifndef RTSP_MSG_H
#define RTSP_MSG_H

/*
 * RTSP 메시지(순수 C): AirPlay 1(RAOP) 접속에서 아이폰이 보내는 요청을 읽고 응답을 만든다.
 * 요청은 HTTP와 같은 모양이다: "METHOD uri RTSP/1.0\r\n" + 헤더 줄들 + 빈 줄 + 본문(Content-Length).
 * 파싱 결과의 포인터는 넘겨준 버퍼 안을 가리키므로 버퍼가 살아 있는 동안만 쓴다.
 */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RTSP_MAX_HEADERS 24

typedef struct {
    const char *name;
    size_t      name_len;
    const char *value;
    size_t      value_len;
} rtsp_header_t;

typedef struct {
    char          method[16];
    char          uri[128];
    int           cseq;                    /* CSeq 헤더가 없으면 -1 */
    size_t        n_headers;
    rtsp_header_t headers[RTSP_MAX_HEADERS];
    const char   *body;
    size_t        body_len;                /* Content-Length가 없으면 0 */
} rtsp_req_t;

/* buf에 완전한 요청이 하나 있으면 소비한 바이트 수(>0), 덜 왔으면 0, 형식 오류면 -1 */
int         rtsp_parse(const char *buf, size_t len, rtsp_req_t *out);
/* 헤더 값(이름은 대소문자 무시). 없으면 NULL */
const char *rtsp_header(const rtsp_req_t *r, const char *name, size_t *value_len);
/*
 * "RTSP/1.0 <code> <이유>\r\nCSeq: <n>\r\nServer: Chiikawatch/1.0\r\n<extra>[Content-Length: <len>\r\n]\r\n<body>"
 * extra는 "\r\n"으로 끝나는 헤더 줄들(NULL 가능). 쓴 바이트 수, cap이 모자라면 0
 */
size_t      rtsp_build_response(char *out, size_t cap, int code, int cseq, const char *extra,
                                const char *body, size_t body_len);
const char *rtsp_reason(int code);

#ifdef __cplusplus
}
#endif

#endif /* RTSP_MSG_H */

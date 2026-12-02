#include <string.h>

#include "unity.h"

#include "rtsp_msg.h"

void setUp(void) {}
void tearDown(void) {}

static const char OPTIONS_REQ[] =
    "OPTIONS * RTSP/1.0\r\n"
    "CSeq: 1\r\n"
    "Apple-Challenge: QUJDREVGR0hJSktMTU5PUA\r\n"
    "User-Agent: AirPlay/770.8.1\r\n"
    "\r\n";

static const char ANNOUNCE_REQ[] =
    "ANNOUNCE rtsp://192.168.0.10/3413821438 RTSP/1.0\r\n"
    "CSeq: 2\r\n"
    "Content-Type: application/sdp\r\n"
    "Content-Length: 5\r\n"
    "\r\n"
    "v=0\r\n";

void test_parse_options_with_challenge(void)
{
    rtsp_req_t r;
    int n = rtsp_parse(OPTIONS_REQ, strlen(OPTIONS_REQ), &r);
    TEST_ASSERT_EQUAL_INT((int)strlen(OPTIONS_REQ), n);
    TEST_ASSERT_EQUAL_STRING("OPTIONS", r.method);
    TEST_ASSERT_EQUAL_STRING("*", r.uri);
    TEST_ASSERT_EQUAL_INT(1, r.cseq);
    TEST_ASSERT_EQUAL_size_t(3, r.n_headers);
    size_t vlen = 0;
    const char *v = rtsp_header(&r, "apple-challenge", &vlen);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_EQUAL_size_t(22, vlen);
    TEST_ASSERT_EQUAL_MEMORY("QUJDREVGR0hJSktMTU5PUA", v, 22);
    TEST_ASSERT_EQUAL_size_t(0, r.body_len);
    TEST_ASSERT_NULL(rtsp_header(&r, "Session", NULL));
}

void test_parse_announce_body(void)
{
    rtsp_req_t r;
    int n = rtsp_parse(ANNOUNCE_REQ, strlen(ANNOUNCE_REQ), &r);
    TEST_ASSERT_EQUAL_INT((int)strlen(ANNOUNCE_REQ), n);
    TEST_ASSERT_EQUAL_STRING("ANNOUNCE", r.method);
    TEST_ASSERT_EQUAL_STRING("rtsp://192.168.0.10/3413821438", r.uri);
    TEST_ASSERT_EQUAL_INT(2, r.cseq);
    TEST_ASSERT_EQUAL_size_t(5, r.body_len);
    TEST_ASSERT_EQUAL_MEMORY("v=0\r\n", r.body, 5);
}

/* Review Focus 4: TCP로 쪼개져 오는 요청 */
void test_parse_partial_then_complete(void)
{
    rtsp_req_t r;
    size_t full = strlen(ANNOUNCE_REQ);
    size_t head_only = full - 5;   /* 빈 줄까지 */
    TEST_ASSERT_EQUAL_INT(0, rtsp_parse(ANNOUNCE_REQ, 20, &r));
    TEST_ASSERT_EQUAL_INT(0, rtsp_parse(ANNOUNCE_REQ, head_only, &r));
    TEST_ASSERT_EQUAL_INT(0, rtsp_parse(ANNOUNCE_REQ, full - 1, &r));
    TEST_ASSERT_EQUAL_INT((int)full, rtsp_parse(ANNOUNCE_REQ, full, &r));
}

/* Review Focus 4: 두 요청이 붙어 올 때 하나씩 소비 */
void test_parse_two_pipelined(void)
{
    char buf[512];
    size_t a = strlen(ANNOUNCE_REQ), b = strlen(OPTIONS_REQ);
    memcpy(buf, ANNOUNCE_REQ, a);
    memcpy(buf + a, OPTIONS_REQ, b);
    rtsp_req_t r;
    int n = rtsp_parse(buf, a + b, &r);
    TEST_ASSERT_EQUAL_INT((int)a, n);
    TEST_ASSERT_EQUAL_STRING("ANNOUNCE", r.method);
    n = rtsp_parse(buf + a, b, &r);
    TEST_ASSERT_EQUAL_INT((int)b, n);
    TEST_ASSERT_EQUAL_STRING("OPTIONS", r.method);
}

void test_parse_garbage_is_error(void)
{
    rtsp_req_t r;
    TEST_ASSERT_EQUAL_INT(-1, rtsp_parse("HELLO\r\n\r\n", 9, &r));
    TEST_ASSERT_EQUAL_INT(-1, rtsp_parse("GET / HTTP/1.1\r\n\r\n", 18, &r));
    const char bad_len[] = "SET_PARAMETER * RTSP/1.0\r\nCSeq: 3\r\nContent-Length: x\r\n\r\n";
    TEST_ASSERT_EQUAL_INT(-1, rtsp_parse(bad_len, strlen(bad_len), &r));
    const char no_colon[] = "OPTIONS * RTSP/1.0\r\nCSeq 3\r\n\r\n";
    TEST_ASSERT_EQUAL_INT(-1, rtsp_parse(no_colon, strlen(no_colon), &r));
}

void test_parse_without_cseq(void)
{
    const char req[] = "OPTIONS * RTSP/1.0\r\n\r\n";
    rtsp_req_t r;
    TEST_ASSERT_EQUAL_INT((int)strlen(req), rtsp_parse(req, strlen(req), &r));
    TEST_ASSERT_EQUAL_INT(-1, r.cseq);
}

void test_parse_long_method_is_error(void)
{
    const char req[] = "AVERYVERYLONGMETHODNAME * RTSP/1.0\r\nCSeq: 1\r\n\r\n";
    rtsp_req_t r;
    TEST_ASSERT_EQUAL_INT(-1, rtsp_parse(req, strlen(req), &r));
}

void test_build_response_with_body(void)
{
    char out[256];
    size_t n = rtsp_build_response(out, sizeof(out), 200, 7, "Public: A\r\n", "volume: 0\r\n", 11);
    const char want[] = "RTSP/1.0 200 OK\r\nCSeq: 7\r\nServer: Chiikawatch/1.0\r\nPublic: A\r\n"
                        "Content-Length: 11\r\n\r\nvolume: 0\r\n";
    TEST_ASSERT_EQUAL_size_t(strlen(want), n);
    TEST_ASSERT_EQUAL_MEMORY(want, out, n);
}

void test_build_response_plain(void)
{
    char out[256];
    size_t n = rtsp_build_response(out, sizeof(out), 453, 4, NULL, NULL, 0);
    const char want[] = "RTSP/1.0 453 Not Enough Bandwidth\r\nCSeq: 4\r\nServer: Chiikawatch/1.0\r\n\r\n";
    TEST_ASSERT_EQUAL_size_t(strlen(want), n);
    TEST_ASSERT_EQUAL_MEMORY(want, out, n);
}

void test_build_response_too_small(void)
{
    char out[10];
    TEST_ASSERT_EQUAL_size_t(0, rtsp_build_response(out, sizeof(out), 200, 1, NULL, NULL, 0));
    char out2[80];
    TEST_ASSERT_EQUAL_size_t(0, rtsp_build_response(out2, sizeof(out2), 200, 1, NULL, "0123456789012345678901234567890123456789", 40));
}

void test_reason_strings(void)
{
    TEST_ASSERT_EQUAL_STRING("OK", rtsp_reason(200));
    TEST_ASSERT_EQUAL_STRING("Bad Request", rtsp_reason(400));
    TEST_ASSERT_EQUAL_STRING("Forbidden", rtsp_reason(403));
    TEST_ASSERT_EQUAL_STRING("Unsupported Media Type", rtsp_reason(415));
    TEST_ASSERT_EQUAL_STRING("Not Enough Bandwidth", rtsp_reason(453));
    TEST_ASSERT_EQUAL_STRING("Method Not Valid in This State", rtsp_reason(455));
    TEST_ASSERT_EQUAL_STRING("Not Implemented", rtsp_reason(501));
    TEST_ASSERT_EQUAL_STRING("Error", rtsp_reason(999));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_options_with_challenge);
    RUN_TEST(test_parse_announce_body);
    RUN_TEST(test_parse_partial_then_complete);
    RUN_TEST(test_parse_two_pipelined);
    RUN_TEST(test_parse_garbage_is_error);
    RUN_TEST(test_parse_without_cseq);
    RUN_TEST(test_parse_long_method_is_error);
    RUN_TEST(test_build_response_with_body);
    RUN_TEST(test_build_response_plain);
    RUN_TEST(test_build_response_too_small);
    RUN_TEST(test_reason_strings);
    return UNITY_END();
}

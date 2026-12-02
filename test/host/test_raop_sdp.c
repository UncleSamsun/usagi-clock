#include <stdio.h>
#include <string.h>

#include "unity.h"

#include "raop_b64.h"
#include "raop_sdp.h"

void setUp(void) {}
void tearDown(void) {}

static uint8_t s_key[256], s_iv[16];

/* 아이폰이 보내는 형태의 SDP. fmtp와 rtpmap은 바꿔 끼울 수 있게 */
static size_t make_sdp(char *out, size_t cap, const char *rtpmap, const char *fmtp, bool with_keys)
{
    char key_b64[400], iv_b64[40];
    for (int i = 0; i < 256; i++) {
        s_key[i] = (uint8_t)(i * 7 + 3);
    }
    for (int i = 0; i < 16; i++) {
        s_iv[i] = (uint8_t)(0xA0 + i);
    }
    raop_b64_encode(s_key, sizeof(s_key), key_b64, sizeof(key_b64), false);
    raop_b64_encode(s_iv, sizeof(s_iv), iv_b64, sizeof(iv_b64), false);
    int n = snprintf(out, cap,
                     "v=0\r\n"
                     "o=iTunes 3413821438 0 IN IP4 192.168.1.5\r\n"
                     "s=iTunes\r\n"
                     "c=IN IP4 192.168.1.5\r\n"
                     "t=0 0\r\n"
                     "m=audio 0 RTP/AVP 96\r\n"
                     "a=rtpmap:96 %s\r\n"
                     "%s%s%s"
                     "%s%s%s%s%s%s",
                     rtpmap,
                     fmtp != NULL ? "a=fmtp:" : "", fmtp != NULL ? fmtp : "", fmtp != NULL ? "\r\n" : "",
                     with_keys ? "a=rsaaeskey:" : "", with_keys ? key_b64 : "", with_keys ? "\r\n" : "",
                     with_keys ? "a=aesiv:" : "", with_keys ? iv_b64 : "", with_keys ? "\r\n" : "");
    return (size_t)n;
}

static const char FMTP_OK[] = "96 352 0 16 40 10 14 2 255 0 0 44100";

void test_sdp_parse_iphone(void)
{
    char sdp[1024];
    size_t n = make_sdp(sdp, sizeof(sdp), "AppleLossless", FMTP_OK, true);
    raop_sdp_t s;
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_OK, raop_sdp_parse(sdp, n, &s));
    const uint32_t want[RAOP_FMTP_N] = { 352, 0, 16, 40, 10, 14, 2, 255, 0, 0, 44100 };
    TEST_ASSERT_EQUAL_UINT32_ARRAY(want, s.fmtp, RAOP_FMTP_N);
    TEST_ASSERT_TRUE(s.encrypted);
    TEST_ASSERT_EQUAL_size_t(256, s.aes_key_enc_len);
    TEST_ASSERT_EQUAL_MEMORY(s_key, s.aes_key_enc, 256);
    TEST_ASSERT_EQUAL_MEMORY(s_iv, s.aes_iv, 16);
}

void test_sdp_lf_only_lines(void)
{
    const char sdp[] = "v=0\na=rtpmap:96 AppleLossless\na=fmtp:96 352 0 16 40 10 14 2 255 0 0 44100\n";
    raop_sdp_t s;
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_OK, raop_sdp_parse(sdp, strlen(sdp), &s));
    TEST_ASSERT_FALSE(s.encrypted);
}

void test_sdp_unencrypted(void)
{
    char sdp[1024];
    size_t n = make_sdp(sdp, sizeof(sdp), "AppleLossless", FMTP_OK, false);
    raop_sdp_t s;
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_OK, raop_sdp_parse(sdp, n, &s));
    TEST_ASSERT_FALSE(s.encrypted);
    TEST_ASSERT_EQUAL_size_t(0, s.aes_key_enc_len);
}

void test_sdp_rejects_pcm(void)
{
    char sdp[1024];
    size_t n = make_sdp(sdp, sizeof(sdp), "L16/44100/2", NULL, true);
    raop_sdp_t s;
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_UNSUPPORTED, raop_sdp_parse(sdp, n, &s));
}

void test_sdp_rejects_48k(void)
{
    char sdp[1024];
    raop_sdp_t s;
    size_t n = make_sdp(sdp, sizeof(sdp), "AppleLossless", "96 352 0 16 40 10 14 2 255 0 0 48000", true);
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_UNSUPPORTED, raop_sdp_parse(sdp, n, &s));
    n = make_sdp(sdp, sizeof(sdp), "AppleLossless", "96 4096 0 16 40 10 14 2 255 0 0 44100", true);
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_UNSUPPORTED, raop_sdp_parse(sdp, n, &s));
    n = make_sdp(sdp, sizeof(sdp), "AppleLossless", "96 352 0 24 40 10 14 2 255 0 0 44100", true);
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_UNSUPPORTED, raop_sdp_parse(sdp, n, &s));
    n = make_sdp(sdp, sizeof(sdp), "AppleLossless", "96 352 0 16 40 10 14 1 255 0 0 44100", true);
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_UNSUPPORTED, raop_sdp_parse(sdp, n, &s));
}

void test_sdp_missing_fmtp(void)
{
    char sdp[1024];
    size_t n = make_sdp(sdp, sizeof(sdp), "AppleLossless", NULL, true);
    raop_sdp_t s;
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_BAD, raop_sdp_parse(sdp, n, &s));
}

void test_sdp_bad_fmtp(void)
{
    char sdp[1024];
    raop_sdp_t s;
    size_t n = make_sdp(sdp, sizeof(sdp), "AppleLossless", "96 352 0 16 40 10 14 2 255 0 0", true);   /* 10개 */
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_BAD, raop_sdp_parse(sdp, n, &s));
    n = make_sdp(sdp, sizeof(sdp), "AppleLossless", "96 352 0 16 40 10 14 2 255 0 0 44100 7", true);   /* 12개 */
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_BAD, raop_sdp_parse(sdp, n, &s));
    n = make_sdp(sdp, sizeof(sdp), "AppleLossless", "96 352 0 16x 40 10 14 2 255 0 0 44100", true);
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_BAD, raop_sdp_parse(sdp, n, &s));
    n = make_sdp(sdp, sizeof(sdp), "AppleLossless", "96 352 0 16 40 10 14 2 255 0 0 99999999999", true);
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_BAD, raop_sdp_parse(sdp, n, &s));
}

void test_sdp_iv_wrong_length(void)
{
    char sdp[512];
    char iv_b64[40];
    uint8_t iv[15] = { 0 };
    raop_b64_encode(iv, sizeof(iv), iv_b64, sizeof(iv_b64), false);
    int n = snprintf(sdp, sizeof(sdp), "a=rtpmap:96 AppleLossless\r\na=fmtp:%s\r\na=rsaaeskey:AAAA\r\na=aesiv:%s\r\n",
                     FMTP_OK, iv_b64);
    raop_sdp_t s;
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_BAD, raop_sdp_parse(sdp, (size_t)n, &s));
}

void test_sdp_key_without_iv(void)
{
    char sdp[256];
    int n = snprintf(sdp, sizeof(sdp), "a=rtpmap:96 AppleLossless\r\na=fmtp:%s\r\na=rsaaeskey:AAAA\r\n", FMTP_OK);
    raop_sdp_t s;
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_BAD, raop_sdp_parse(sdp, (size_t)n, &s));
}

void test_sdp_bad_key_b64(void)
{
    char sdp[256];
    int n = snprintf(sdp, sizeof(sdp), "a=rtpmap:96 AppleLossless\r\na=fmtp:%s\r\na=rsaaeskey:**\r\n", FMTP_OK);
    raop_sdp_t s;
    TEST_ASSERT_EQUAL_INT(RAOP_SDP_BAD, raop_sdp_parse(sdp, (size_t)n, &s));
}

void test_alac_cookie_bytes(void)
{
    const uint32_t f[RAOP_FMTP_N] = { 352, 0, 16, 40, 10, 14, 2, 255, 0, 0, 44100 };
    const uint8_t want[24] = { 0x00, 0x00, 0x01, 0x60, 0x00, 0x10, 0x28, 0x0a, 0x0e, 0x02, 0x00, 0xff,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xac, 0x44 };
    uint8_t out[24];
    raop_alac_cookie(f, out);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(want, out, 24);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_sdp_parse_iphone);
    RUN_TEST(test_sdp_lf_only_lines);
    RUN_TEST(test_sdp_unencrypted);
    RUN_TEST(test_sdp_rejects_pcm);
    RUN_TEST(test_sdp_rejects_48k);
    RUN_TEST(test_sdp_missing_fmtp);
    RUN_TEST(test_sdp_bad_fmtp);
    RUN_TEST(test_sdp_iv_wrong_length);
    RUN_TEST(test_sdp_key_without_iv);
    RUN_TEST(test_sdp_bad_key_b64);
    RUN_TEST(test_alac_cookie_bytes);
    return UNITY_END();
}

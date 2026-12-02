#include <string.h>

#include "unity.h"

#include "raop_rtp.h"

void setUp(void) {}
void tearDown(void) {}

static size_t make_audio(uint8_t *out, uint8_t type, uint16_t seq, uint32_t ts, size_t body)
{
    out[0] = 0x80;
    out[1] = type;
    out[2] = (uint8_t)(seq >> 8);
    out[3] = (uint8_t)seq;
    out[4] = (uint8_t)(ts >> 24);
    out[5] = (uint8_t)(ts >> 16);
    out[6] = (uint8_t)(ts >> 8);
    out[7] = (uint8_t)ts;
    memset(out + 8, 0x11, 4);   /* SSRC */
    for (size_t i = 0; i < body; i++) {
        out[12 + i] = (uint8_t)i;
    }
    return 12 + body;
}

void test_rtp_audio(void)
{
    uint8_t buf[64];
    size_t n = make_audio(buf, 0x60, 5, 352, 20);
    rtp_pkt_t p;
    TEST_ASSERT_EQUAL_INT(RTP_AUDIO, raop_rtp_parse(buf, n, &p));
    TEST_ASSERT_EQUAL_UINT16(5, p.seq);
    TEST_ASSERT_EQUAL_UINT32(352, p.timestamp);
    TEST_ASSERT_EQUAL_size_t(20, p.payload_len);
    TEST_ASSERT_EQUAL_PTR(buf + 12, p.payload);
}

/* 시작·FLUSH 뒤 첫 패킷은 마커 비트가 선 0xE0으로 온다 */
void test_rtp_marker_bit_ignored(void)
{
    uint8_t buf[64];
    size_t n = make_audio(buf, 0xE0, 9, 0, 4);
    rtp_pkt_t p;
    TEST_ASSERT_EQUAL_INT(RTP_AUDIO, raop_rtp_parse(buf, n, &p));
    TEST_ASSERT_EQUAL_UINT16(9, p.seq);
}

void test_rtp_resent(void)
{
    uint8_t buf[80] = { 0x80, 0xD6, 0x00, 0x01 };
    size_t n = 4 + make_audio(buf + 4, 0x60, 5, 704, 16);
    rtp_pkt_t p;
    TEST_ASSERT_EQUAL_INT(RTP_RESENT_AUDIO, raop_rtp_parse(buf, n, &p));
    TEST_ASSERT_EQUAL_UINT16(5, p.seq);
    TEST_ASSERT_EQUAL_UINT32(704, p.timestamp);
    TEST_ASSERT_EQUAL_size_t(16, p.payload_len);

    uint8_t bad[20] = { 0x80, 0xD6, 0, 1, 0x80, 0x54 };   /* 안쪽이 소리가 아님 */
    TEST_ASSERT_EQUAL_INT(RTP_BAD, raop_rtp_parse(bad, sizeof(bad), &p));
    TEST_ASSERT_EQUAL_INT(RTP_BAD, raop_rtp_parse(bad, 13, &p));     /* 안쪽이 12바이트 미만 */
}

void test_rtp_sync_and_short(void)
{
    uint8_t sync[20] = { 0x90, 0xD4, 0x00, 0x07 };
    rtp_pkt_t p;
    TEST_ASSERT_EQUAL_INT(RTP_SYNC, raop_rtp_parse(sync, sizeof(sync), &p));
    TEST_ASSERT_EQUAL_INT(RTP_BAD, raop_rtp_parse(sync, 8, &p));
    uint8_t timing[32] = { 0x80, 0xD3 };
    TEST_ASSERT_EQUAL_INT(RTP_OTHER, raop_rtp_parse(timing, sizeof(timing), &p));
}

void test_resend_req_bytes(void)
{
    uint8_t out[8];
    const uint8_t want[8] = { 0x80, 0xD5, 0x00, 0x01, 0x00, 0x64, 0x00, 0x03 };
    TEST_ASSERT_EQUAL_size_t(8, raop_rtp_resend_req(out, 1, 100, 3));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(want, out, 8);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_rtp_audio);
    RUN_TEST(test_rtp_marker_bit_ignored);
    RUN_TEST(test_rtp_resent);
    RUN_TEST(test_rtp_sync_and_short);
    RUN_TEST(test_resend_req_bytes);
    return UNITY_END();
}

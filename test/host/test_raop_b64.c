#include <string.h>

#include "unity.h"

#include "raop_b64.h"

void setUp(void) {}
void tearDown(void) {}

void test_b64_roundtrip_padded(void)
{
    char enc[16];
    TEST_ASSERT_EQUAL_size_t(8, raop_b64_encode((const uint8_t *)"hello", 5, enc, sizeof(enc), true));
    TEST_ASSERT_EQUAL_STRING("aGVsbG8=", enc);
    uint8_t dec[16];
    TEST_ASSERT_EQUAL_size_t(5, raop_b64_decode("aGVsbG8=", 8, dec, sizeof(dec)));
    TEST_ASSERT_EQUAL_MEMORY("hello", dec, 5);
}

/* Review Focus 5: 아이폰은 '=' 없이 보낸다 */
void test_b64_decode_unpadded(void)
{
    uint8_t dec[16];
    TEST_ASSERT_EQUAL_size_t(5, raop_b64_decode("aGVsbG8", 7, dec, sizeof(dec)));
    TEST_ASSERT_EQUAL_MEMORY("hello", dec, 5);
    TEST_ASSERT_EQUAL_size_t(4, raop_b64_decode("aGVsbA", 6, dec, sizeof(dec)));
    TEST_ASSERT_EQUAL_MEMORY("hell", dec, 4);
}

/* Review Focus 5: 줄바꿈 섞인 키 */
void test_b64_decode_skips_whitespace(void)
{
    uint8_t dec[16];
    const char *in = "aGVs\r\nbG8=";
    TEST_ASSERT_EQUAL_size_t(5, raop_b64_decode(in, strlen(in), dec, sizeof(dec)));
    TEST_ASSERT_EQUAL_MEMORY("hello", dec, 5);
}

void test_b64_encode_no_pad(void)
{
    uint8_t in[16];
    for (int i = 0; i < 16; i++) {
        in[i] = (uint8_t)i;
    }
    char enc[32];
    TEST_ASSERT_EQUAL_size_t(22, raop_b64_encode(in, 16, enc, sizeof(enc), false));
    TEST_ASSERT_EQUAL_STRING("AAECAwQFBgcICQoLDA0ODw", enc);
    uint8_t back[16];
    TEST_ASSERT_EQUAL_size_t(16, raop_b64_decode(enc, 22, back, sizeof(back)));
    TEST_ASSERT_EQUAL_MEMORY(in, back, 16);
}

void test_b64_decode_bad_char(void)
{
    uint8_t dec[16];
    TEST_ASSERT_EQUAL_size_t(0, raop_b64_decode("aGV*bG8=", 8, dec, sizeof(dec)));
    TEST_ASSERT_EQUAL_size_t(0, raop_b64_decode("a", 1, dec, sizeof(dec)));        /* 남는 6비트만 */
    TEST_ASSERT_EQUAL_size_t(0, raop_b64_decode("aGVs=bG8", 8, dec, sizeof(dec))); /* '=' 뒤 글자 */
}

void test_b64_cap_too_small(void)
{
    uint8_t dec[4];
    TEST_ASSERT_EQUAL_size_t(0, raop_b64_decode("aGVsbG8=", 8, dec, sizeof(dec)));
    char enc[8];
    TEST_ASSERT_EQUAL_size_t(0, raop_b64_encode((const uint8_t *)"hello", 5, enc, sizeof(enc), true));
    TEST_ASSERT_EQUAL_size_t(7, raop_b64_encode((const uint8_t *)"hello", 5, enc, sizeof(enc), false));
    TEST_ASSERT_EQUAL_STRING("aGVsbG8", enc);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_b64_roundtrip_padded);
    RUN_TEST(test_b64_decode_unpadded);
    RUN_TEST(test_b64_decode_skips_whitespace);
    RUN_TEST(test_b64_encode_no_pad);
    RUN_TEST(test_b64_decode_bad_char);
    RUN_TEST(test_b64_cap_too_small);
    return UNITY_END();
}

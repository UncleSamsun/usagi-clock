#include <stdlib.h>
#include <string.h>

#include "unity.h"

#include "raop_jitter.h"

static uint8_t *s_mem;
static raop_jitter_t s_j;

void setUp(void)
{
    s_mem = malloc((size_t)RAOP_JIT_SLOTS * RAOP_JIT_SLOT_BYTES);
    raop_jitter_init(&s_j, s_mem);
}

void tearDown(void)
{
    free(s_mem);
}

/* 패킷 내용은 번호의 아래 바이트 4개 */
static jit_put_t put(uint16_t seq, uint16_t *gf, uint16_t *gc)
{
    uint8_t d[4] = { (uint8_t)seq, (uint8_t)seq, (uint8_t)seq, (uint8_t)seq };
    uint16_t a, b;
    return raop_jitter_put(&s_j, seq, d, sizeof(d), gf != NULL ? gf : &a, gc != NULL ? gc : &b);
}

static void expect_got(uint16_t seq)
{
    uint8_t out[RAOP_JIT_SLOT_BYTES];
    size_t len = 0;
    TEST_ASSERT_EQUAL_INT(JIT_GOT, raop_jitter_get(&s_j, out, sizeof(out), &len));
    TEST_ASSERT_EQUAL_size_t(4, len);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)seq, out[0]);
}

static jit_get_t get_kind(void)
{
    uint8_t out[RAOP_JIT_SLOT_BYTES];
    size_t len;
    return raop_jitter_get(&s_j, out, sizeof(out), &len);
}

void test_jitter_empty_before_first(void)
{
    TEST_ASSERT_EQUAL_UINT16(0, raop_jitter_span(&s_j));
    TEST_ASSERT_EQUAL_INT(JIT_EMPTY, get_kind());
}

void test_jitter_in_order(void)
{
    uint16_t gc = 9;
    TEST_ASSERT_EQUAL_INT(JIT_STORED, put(10, NULL, &gc));
    TEST_ASSERT_EQUAL_UINT16(0, gc);
    TEST_ASSERT_EQUAL_INT(JIT_STORED, put(11, NULL, &gc));
    TEST_ASSERT_EQUAL_INT(JIT_STORED, put(12, NULL, &gc));
    TEST_ASSERT_EQUAL_UINT16(0, gc);
    TEST_ASSERT_EQUAL_UINT16(3, raop_jitter_span(&s_j));
    expect_got(10);
    expect_got(11);
    expect_got(12);
    TEST_ASSERT_EQUAL_INT(JIT_EMPTY, get_kind());
    TEST_ASSERT_EQUAL_UINT16(0, raop_jitter_span(&s_j));
}

void test_jitter_gap_missing(void)
{
    uint16_t gf = 0, gc = 0;
    put(10, NULL, NULL);
    TEST_ASSERT_EQUAL_INT(JIT_STORED, put(13, &gf, &gc));
    TEST_ASSERT_EQUAL_UINT16(11, gf);
    TEST_ASSERT_EQUAL_UINT16(2, gc);
    TEST_ASSERT_EQUAL_UINT16(4, raop_jitter_span(&s_j));
    expect_got(10);
    TEST_ASSERT_EQUAL_INT(JIT_MISSING, get_kind());
    TEST_ASSERT_EQUAL_INT(JIT_MISSING, get_kind());
    expect_got(13);
}

void test_jitter_reorder_fills_gap(void)
{
    uint16_t gc = 0;
    put(10, NULL, NULL);
    put(13, NULL, NULL);
    TEST_ASSERT_EQUAL_INT(JIT_STORED, put(11, NULL, &gc));   /* 뒤늦게 온 재전송 */
    TEST_ASSERT_EQUAL_UINT16(0, gc);                           /* 새 빈 번호는 아님 */
    TEST_ASSERT_EQUAL_UINT16(4, raop_jitter_span(&s_j));
    expect_got(10);
    expect_got(11);
    TEST_ASSERT_EQUAL_INT(JIT_MISSING, get_kind());
    expect_got(13);
}

void test_jitter_late_and_dup(void)
{
    put(10, NULL, NULL);
    put(11, NULL, NULL);
    expect_got(10);
    TEST_ASSERT_EQUAL_INT(JIT_LATE, put(10, NULL, NULL));
    TEST_ASSERT_EQUAL_INT(JIT_DUP, put(11, NULL, NULL));
    expect_got(11);
}

/* Review Focus 2: 65535 → 0 */
void test_jitter_wraparound(void)
{
    uint16_t gc = 0;
    put(65534, NULL, &gc);
    put(65535, NULL, &gc);
    TEST_ASSERT_EQUAL_UINT16(0, gc);
    TEST_ASSERT_EQUAL_INT(JIT_STORED, put(0, NULL, &gc));
    TEST_ASSERT_EQUAL_UINT16(0, gc);
    TEST_ASSERT_EQUAL_INT(JIT_STORED, put(1, NULL, &gc));
    TEST_ASSERT_EQUAL_UINT16(0, gc);
    TEST_ASSERT_EQUAL_UINT16(4, raop_jitter_span(&s_j));
    expect_got(65534);
    expect_got(65535);
    expect_got(0);
    TEST_ASSERT_EQUAL_INT(JIT_LATE, put(65535, NULL, NULL));
    expect_got(1);
}

void test_jitter_far_ahead_resets(void)
{
    put(10, NULL, NULL);
    put(11, NULL, NULL);
    TEST_ASSERT_EQUAL_INT(JIT_STORED, put(10 + RAOP_JIT_SLOTS - 1, NULL, NULL));   /* 아직 칸 안 */
    TEST_ASSERT_EQUAL_INT(JIT_RESET, put(10 + RAOP_JIT_SLOTS, NULL, NULL));
    TEST_ASSERT_EQUAL_UINT16(1, raop_jitter_span(&s_j));
    expect_got((uint16_t)(10 + RAOP_JIT_SLOTS));
    TEST_ASSERT_EQUAL_INT(JIT_EMPTY, get_kind());
}

void test_jitter_too_big(void)
{
    static uint8_t big[RAOP_JIT_SLOT_BYTES + 1];
    uint16_t a, b;
    TEST_ASSERT_EQUAL_INT(JIT_TOO_BIG, raop_jitter_put(&s_j, 1, big, sizeof(big), &a, &b));
    TEST_ASSERT_EQUAL_INT(JIT_STORED, raop_jitter_put(&s_j, 1, big, RAOP_JIT_SLOT_BYTES, &a, &b));
}

void test_jitter_get_small_cap_is_missing(void)
{
    put(10, NULL, NULL);
    uint8_t out[2];
    size_t len = 7;
    TEST_ASSERT_EQUAL_INT(JIT_MISSING, raop_jitter_get(&s_j, out, sizeof(out), &len));
    TEST_ASSERT_EQUAL_size_t(0, len);
}

void test_jitter_flush(void)
{
    put(10, NULL, NULL);
    put(11, NULL, NULL);
    raop_jitter_flush(&s_j);
    TEST_ASSERT_EQUAL_UINT16(0, raop_jitter_span(&s_j));
    TEST_ASSERT_EQUAL_INT(JIT_EMPTY, get_kind());
    TEST_ASSERT_EQUAL_INT(JIT_STORED, put(500, NULL, NULL));
    TEST_ASSERT_EQUAL_UINT16(500, s_j.head);
    expect_got(500);
}

/* 검토 지적 1: RTP-Info seq로 시작점을 정하면 그 전(다른 아이폰의 남은 패킷 등)은 버린다 */
void test_jitter_anchor(void)
{
    put(40000, NULL, NULL);   /* 엉뚱한 패킷이 먼저 와도 */
    raop_jitter_anchor(&s_j, 100);
    TEST_ASSERT_EQUAL_UINT16(0, raop_jitter_span(&s_j));
    TEST_ASSERT_EQUAL_INT(JIT_EMPTY, get_kind());
    TEST_ASSERT_EQUAL_INT(JIT_LATE, put(99, NULL, NULL));
    uint16_t gc = 9;
    TEST_ASSERT_EQUAL_INT(JIT_STORED, put(100, NULL, &gc));
    TEST_ASSERT_EQUAL_UINT16(0, gc);
    expect_got(100);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_jitter_empty_before_first);
    RUN_TEST(test_jitter_in_order);
    RUN_TEST(test_jitter_gap_missing);
    RUN_TEST(test_jitter_reorder_fills_gap);
    RUN_TEST(test_jitter_late_and_dup);
    RUN_TEST(test_jitter_wraparound);
    RUN_TEST(test_jitter_far_ahead_resets);
    RUN_TEST(test_jitter_too_big);
    RUN_TEST(test_jitter_get_small_cap_is_missing);
    RUN_TEST(test_jitter_flush);
    RUN_TEST(test_jitter_anchor);
    return UNITY_END();
}

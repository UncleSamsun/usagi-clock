#include <math.h>

#include "unity.h"

#include "raop_pcm.h"

void setUp(void) {}
void tearDown(void) {}

void test_mono_mix(void)
{
    const int16_t st[] = { 1000, 3000, 32767, 32767, -32768, -32768, 1, 0, -1, 0 };
    int16_t mono[5];
    raop_pcm_to_mono(st, 5, mono);
    TEST_ASSERT_EQUAL_INT16(2000, mono[0]);
    TEST_ASSERT_EQUAL_INT16(32767, mono[1]);
    TEST_ASSERT_EQUAL_INT16(-32768, mono[2]);
    TEST_ASSERT_EQUAL_INT16(0, mono[3]);
    TEST_ASSERT_EQUAL_INT16(-1, mono[4]);
}

void test_mono_in_place(void)
{
    int16_t buf[] = { 10, 20, 30, 50, -4, -6 };
    raop_pcm_to_mono(buf, 3, buf);
    TEST_ASSERT_EQUAL_INT16(15, buf[0]);
    TEST_ASSERT_EQUAL_INT16(40, buf[1]);
    TEST_ASSERT_EQUAL_INT16(-5, buf[2]);
}

void test_volume_db(void)
{
    TEST_ASSERT_EQUAL_UINT8(0, raop_volume_from_db(-144.0f));
    TEST_ASSERT_EQUAL_UINT8(0, raop_volume_from_db(-30.0f));
    TEST_ASSERT_EQUAL_UINT8(0, raop_volume_from_db(-31.0f));
    TEST_ASSERT_EQUAL_UINT8(50, raop_volume_from_db(-15.0f));
    TEST_ASSERT_EQUAL_UINT8(100, raop_volume_from_db(0.0f));
    TEST_ASSERT_EQUAL_UINT8(100, raop_volume_from_db(-0.1f));
    TEST_ASSERT_EQUAL_UINT8(100, raop_volume_from_db(3.0f));
    TEST_ASSERT_EQUAL_UINT8(0, raop_volume_from_db(NAN));
}

void test_drift(void)
{
    TEST_ASSERT_EQUAL_INT(0, raop_drift_adjust(88200));
    TEST_ASSERT_EQUAL_INT(0, raop_drift_adjust(88200 + 11025));
    TEST_ASSERT_EQUAL_INT(0, raop_drift_adjust(88200 - 11025));
    TEST_ASSERT_EQUAL_INT(-1, raop_drift_adjust(88200 + 11026));
    TEST_ASSERT_EQUAL_INT(1, raop_drift_adjust(88200 - 11026));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_mono_mix);
    RUN_TEST(test_mono_in_place);
    RUN_TEST(test_volume_db);
    RUN_TEST(test_drift);
    return UNITY_END();
}

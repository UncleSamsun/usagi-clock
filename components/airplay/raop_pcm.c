#include "raop_pcm.h"

#include <math.h>

void raop_pcm_to_mono(const int16_t *stereo, size_t frames, int16_t *mono)
{
    for (size_t i = 0; i < frames; i++) {
        int32_t sum = (int32_t)stereo[2 * i] + (int32_t)stereo[2 * i + 1];
        mono[i] = (int16_t)(sum >> 1);   /* 산술 시프트: -32768..32767 안에 든다 */
    }
}

uint8_t raop_volume_from_db(float db)
{
    if (!(db > -30.0f)) {   /* NaN, -144(음소거), -30 이하 */
        return 0;
    }
    if (db >= 0.0f) {
        return 100;
    }
    return (uint8_t)lroundf((db + 30.0f) / 30.0f * 100.0f);
}

int raop_drift_adjust(int32_t fill_frames)
{
    if (fill_frames > RAOP_TARGET_FRAMES + RAOP_DRIFT_BAND) {
        return -1;
    }
    if (fill_frames < RAOP_TARGET_FRAMES - RAOP_DRIFT_BAND) {
        return 1;
    }
    return 0;
}

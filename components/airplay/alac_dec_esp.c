#include "alac_dec_esp.h"

#include <string.h>

#include "esp_alac_dec.h"
#include "esp_log.h"

static const char *TAG = "alac";

static void *s_dec;
static uint8_t s_cookie[24];
static bool s_first_ok;
static uint32_t s_fail_run;   /* 연속 실패. 경고는 처음과 500번마다만(검토 지적 3: 우선순위 10 작업의 로그 홍수 방지) */

esp_err_t alac_dec_open(const uint8_t cookie[24])
{
    alac_dec_close();
    memcpy(s_cookie, cookie, sizeof(s_cookie));
    /* [실물 확인] 이 해독기가 맨 24바이트 쿠키를 받는지는 문서에 없다(설계 4.4). 안 되면 'alac' 아톰 머리를 붙여 본다 */
    esp_alac_dec_cfg_t cfg = { .codec_spec_info = s_cookie, .spec_info_len = sizeof(s_cookie) };
    esp_audio_err_t r = esp_alac_dec_open(&cfg, sizeof(cfg), &s_dec);
    if (r != ESP_AUDIO_ERR_OK) {
        ESP_LOGE(TAG, "open failed: %d", (int)r);
        s_dec = NULL;
        return ESP_FAIL;
    }
    s_first_ok = false;
    s_fail_run = 0;
    return ESP_OK;
}

size_t alac_dec_decode(const uint8_t *in, size_t len, int16_t *out, size_t out_frames)
{
    if (s_dec == NULL) {
        return 0;
    }
    esp_audio_dec_in_raw_t raw = { .buffer = (uint8_t *)in, .len = (uint32_t)len };
    esp_audio_dec_out_frame_t frame = { .buffer = (uint8_t *)out, .len = (uint32_t)(out_frames * 2 * sizeof(int16_t)) };
    esp_audio_dec_info_t info = { 0 };
    esp_audio_err_t r = esp_alac_dec_decode(s_dec, &raw, &frame, &info);
    if (r != ESP_AUDIO_ERR_OK) {
        if (s_fail_run++ % 500 == 0) {
            ESP_LOGW(TAG, "decode failed: %d (len %u, %lu in a row)", (int)r, (unsigned)len, (unsigned long)s_fail_run);
        }
        return 0;
    }
    s_fail_run = 0;
    if (!s_first_ok) {
        s_first_ok = true;
        ESP_LOGI(TAG, "first frame: %u Hz, %u ch, %u bit, %u bytes", (unsigned)info.sample_rate,
                 (unsigned)info.channel, (unsigned)info.bits_per_sample, (unsigned)frame.decoded_size);
    }
    return frame.decoded_size / (2 * sizeof(int16_t));
}

void alac_dec_close(void)
{
    if (s_dec != NULL) {
        esp_alac_dec_close(s_dec);
        s_dec = NULL;
    }
}

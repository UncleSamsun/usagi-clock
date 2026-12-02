#ifndef ALAC_DEC_ESP_H
#define ALAC_DEC_ESP_H

/* ALAC 해독(espressif/esp_audio_codec의 esp_alac_dec 감싸기). 오디오 작업에서만 부른다 */

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* cookie: ALACSpecificConfig 24바이트(raop_alac_cookie). 이미 열려 있으면 닫고 다시 연다 */
esp_err_t alac_dec_open(const uint8_t cookie[24]);
/* 한 패킷을 16비트 스테레오(L,R 번갈아)로. 프레임 수, 실패 0 */
size_t    alac_dec_decode(const uint8_t *in, size_t len, int16_t *out, size_t out_frames);
void      alac_dec_close(void);

#ifdef __cplusplus
}
#endif

#endif /* ALAC_DEC_ESP_H */

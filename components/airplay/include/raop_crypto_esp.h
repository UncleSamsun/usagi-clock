#ifndef RAOP_CRYPTO_ESP_H
#define RAOP_CRYPTO_ESP_H

/*
 * RAOP 암호(PSA Crypto, ESP-IDF 6.1의 mbedtls 4).
 *   - Apple-Challenge 서명: 공지된 AirPort 개인키로 PKCS#1 v1.5 원문 서명
 *   - rsaaeskey 풀기: RSA OAEP(SHA-1)
 *   - 소리 패킷: AES-128-CBC, 16바이트 단위까지만(꼬리는 평문), 매 패킷 IV를 처음부터
 */

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "raop_session.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t raop_crypto_init(void);
extern const raop_crypto_t raop_crypto;   /* sign, decrypt_key (세션에 넘긴다) */

/* 세션의 AES 키를 바꾼다(UDP 작업에서만) */
esp_err_t raop_crypto_set_aes_key(const uint8_t key[16]);
/* buf(len)를 제자리에서 푼다. 16바이트 단위까지만, 꼬리는 그대로. UDP 작업에서만 */
void      raop_crypto_decrypt_packet(const uint8_t iv[16], uint8_t *buf, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* RAOP_CRYPTO_ESP_H */

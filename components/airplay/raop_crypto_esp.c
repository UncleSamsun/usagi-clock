#include "raop_crypto_esp.h"

#include <string.h>

#include "airport_key.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "psa/crypto.h"
#include "raop_b64.h"

static const char *TAG = "raop_crypto";

static psa_key_id_t s_sign_key;   /* 같은 키를 용도별로 두 번 넣는다(PSA 키는 알고리즘 하나만 허용) */
static psa_key_id_t s_oaep_key;
static psa_key_id_t s_aes_key;

static esp_err_t import_rsa(const uint8_t *der, size_t n, psa_key_usage_t usage, psa_algorithm_t alg, psa_key_id_t *id)
{
    psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&a, PSA_KEY_TYPE_RSA_KEY_PAIR);
    psa_set_key_usage_flags(&a, usage);
    psa_set_key_algorithm(&a, alg);
    psa_status_t st = psa_import_key(&a, der, n, id);
    psa_reset_key_attributes(&a);
    if (st != PSA_SUCCESS) {
        ESP_LOGE(TAG, "rsa import failed: %d", (int)st);
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t raop_crypto_init(void)
{
    if (psa_crypto_init() != PSA_SUCCESS) {
        return ESP_FAIL;
    }
    /* PEM 본문(base64)을 DER(PKCS#1 RSAPrivateKey)로. PSA는 이 형식을 그대로 받는다 */
    EXT_RAM_BSS_ATTR static uint8_t der[1400];
    size_t n = raop_b64_decode(AIRPORT_KEY_B64, strlen(AIRPORT_KEY_B64), der, sizeof(der));
    if (n == 0) {
        ESP_LOGE(TAG, "key base64 broken");
        return ESP_FAIL;
    }
    esp_err_t err = import_rsa(der, n, PSA_KEY_USAGE_SIGN_HASH, PSA_ALG_RSA_PKCS1V15_SIGN_RAW, &s_sign_key);
    if (err == ESP_OK) {
        err = import_rsa(der, n, PSA_KEY_USAGE_DECRYPT, PSA_ALG_RSA_OAEP(PSA_ALG_SHA_1), &s_oaep_key);
    }
    memset(der, 0, sizeof(der));
    return err;
}

static size_t sign(void *ctx, const uint8_t *msg, size_t len, uint8_t *out, size_t cap)
{
    (void)ctx;
    size_t sig_len = 0;
    psa_status_t st = psa_sign_hash(s_sign_key, PSA_ALG_RSA_PKCS1V15_SIGN_RAW, msg, len, out, cap, &sig_len);
    if (st != PSA_SUCCESS) {
        ESP_LOGW(TAG, "sign failed: %d", (int)st);
        return 0;
    }
    return sig_len;
}

static bool decrypt_key(void *ctx, const uint8_t *in, size_t len, uint8_t key[16])
{
    (void)ctx;
    uint8_t out[256];
    size_t olen = 0;
    psa_status_t st = psa_asymmetric_decrypt(s_oaep_key, PSA_ALG_RSA_OAEP(PSA_ALG_SHA_1), in, len, NULL, 0,
                                             out, sizeof(out), &olen);
    if (st != PSA_SUCCESS || olen != 16) {
        ESP_LOGW(TAG, "aes key decrypt failed: %d (len %u)", (int)st, (unsigned)olen);
        return false;
    }
    memcpy(key, out, 16);
    memset(out, 0, sizeof(out));
    return true;
}

const raop_crypto_t raop_crypto = { .sign = sign, .decrypt_key = decrypt_key, .ctx = NULL };

esp_err_t raop_crypto_set_aes_key(const uint8_t key[16])
{
    if (s_aes_key != 0) {
        psa_destroy_key(s_aes_key);
        s_aes_key = 0;
    }
    psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&a, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&a, 128);
    psa_set_key_usage_flags(&a, PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&a, PSA_ALG_CBC_NO_PADDING);
    psa_status_t st = psa_import_key(&a, key, 16, &s_aes_key);
    psa_reset_key_attributes(&a);
    return st == PSA_SUCCESS ? ESP_OK : ESP_FAIL;
}

void raop_crypto_decrypt_packet(const uint8_t iv[16], uint8_t *buf, size_t len)
{
    EXT_RAM_BSS_ATTR static uint8_t tmp[2048];
    size_t n = len & ~(size_t)15;
    if (n == 0 || n > sizeof(tmp) || s_aes_key == 0) {
        return;
    }
    psa_cipher_operation_t op = PSA_CIPHER_OPERATION_INIT;
    size_t o1 = 0, o2 = 0;
    if (psa_cipher_decrypt_setup(&op, s_aes_key, PSA_ALG_CBC_NO_PADDING) == PSA_SUCCESS &&
        psa_cipher_set_iv(&op, iv, 16) == PSA_SUCCESS &&
        psa_cipher_update(&op, buf, n, tmp, sizeof(tmp), &o1) == PSA_SUCCESS &&
        psa_cipher_finish(&op, tmp + o1, sizeof(tmp) - o1, &o2) == PSA_SUCCESS && o1 + o2 == n) {
        memcpy(buf, tmp, n);
    } else {
        psa_cipher_abort(&op);
    }
}

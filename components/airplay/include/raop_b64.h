#ifndef RAOP_B64_H
#define RAOP_B64_H

/*
 * base64(순수 C). 아이폰은 rsaaeskey·aesiv·Apple-Challenge를 '=' 없이 보내고,
 * Apple-Response도 '=' 없이 돌려받기를 기대한다.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* '=' 없음, 공백·줄바꿈 섞임 허용. 바이트 수, 잘못된 글자나 cap 부족이면 0 */
size_t raop_b64_decode(const char *in, size_t in_len, uint8_t *out, size_t cap);
/* 글자 수(끝 0 제외). pad=false면 '='를 붙이지 않는다. 끝 0까지 cap이 모자라면 0 */
size_t raop_b64_encode(const uint8_t *in, size_t n, char *out, size_t cap, bool pad);

#ifdef __cplusplus
}
#endif

#endif /* RAOP_B64_H */

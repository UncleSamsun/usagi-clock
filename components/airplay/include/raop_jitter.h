#ifndef RAOP_JITTER_H
#define RAOP_JITTER_H

/*
 * 지터 버퍼(순수 C): 소리 패킷을 순서 번호(16비트, 한 바퀴 돌면 0부터) 자리에 넣고 차례대로 꺼낸다.
 * 칸 512개 × 1,536바이트(약 4초). 메모리는 호출자가 PSRAM에 한 번 잡아 준다.
 * 잠금은 없다. 넣는 작업과 꺼내는 작업이 다르면 호출자가 감싼다.
 * 번호 비교는 (int16_t)(a - b)로 한다.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RAOP_JIT_SLOTS      512
#define RAOP_JIT_SLOT_BYTES 1536
#define RAOP_START_PACKETS  250   /* 2.0초(352프레임 × 250 ≈ 88,000) 쌓이면 재생 시작 */

typedef struct {
    uint8_t *mem;                       /* RAOP_JIT_SLOTS × RAOP_JIT_SLOT_BYTES */
    uint16_t len[RAOP_JIT_SLOTS];
    bool     full[RAOP_JIT_SLOTS];
    bool     anchored;                  /* 첫 패킷을 받아 head가 정해졌는지 */
    uint16_t head;                      /* 다음에 꺼낼 번호 */
    uint16_t top;                       /* 받은 가장 큰 번호 + 1 */
} raop_jitter_t;

typedef enum { JIT_STORED = 0, JIT_LATE, JIT_DUP, JIT_RESET, JIT_TOO_BIG } jit_put_t;
typedef enum { JIT_GOT = 0, JIT_MISSING, JIT_EMPTY } jit_get_t;

void      raop_jitter_init(raop_jitter_t *j, uint8_t *mem);
/*
 * 새로 빈 번호가 생기면 *gap_count > 0이고 *gap_first가 첫 빈 번호다.
 * head보다 앞선 거리가 칸 수 이상이면 모두 비우고 그 번호부터 다시 쌓는다(JIT_RESET).
 */
jit_put_t raop_jitter_put(raop_jitter_t *j, uint16_t seq, const uint8_t *data, size_t len,
                          uint16_t *gap_first, uint16_t *gap_count);
/* head를 하나 꺼내고 head를 1 늘린다. 빈 칸이면 JIT_MISSING(그래도 head는 늘어남), 쌓인 게 없으면 JIT_EMPTY */
jit_get_t raop_jitter_get(raop_jitter_t *j, uint8_t *out, size_t cap, size_t *len);
uint16_t  raop_jitter_span(const raop_jitter_t *j);   /* top - head (빈 칸 포함) */
void      raop_jitter_flush(raop_jitter_t *j);        /* 모두 비우고 다음 패킷에서 다시 시작 */
/* 모두 비우고 seq부터 받는다(RECORD·FLUSH의 RTP-Info seq). 그보다 앞선 번호는 JIT_LATE */
void      raop_jitter_anchor(raop_jitter_t *j, uint16_t seq);

#ifdef __cplusplus
}
#endif

#endif /* RAOP_JITTER_H */

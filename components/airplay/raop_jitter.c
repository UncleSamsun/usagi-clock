#include "raop_jitter.h"

#include <string.h>

static size_t slot_of(uint16_t seq) { return (size_t)seq % RAOP_JIT_SLOTS; }

static void clear_slots(raop_jitter_t *j)
{
    memset(j->full, 0, sizeof(j->full));
    memset(j->len, 0, sizeof(j->len));
}

void raop_jitter_init(raop_jitter_t *j, uint8_t *mem)
{
    memset(j, 0, sizeof(*j));
    j->mem = mem;
}

static void store(raop_jitter_t *j, uint16_t seq, const uint8_t *data, size_t len)
{
    size_t i = slot_of(seq);
    memcpy(j->mem + i * RAOP_JIT_SLOT_BYTES, data, len);
    j->len[i] = (uint16_t)len;
    j->full[i] = true;
}

jit_put_t raop_jitter_put(raop_jitter_t *j, uint16_t seq, const uint8_t *data, size_t len,
                          uint16_t *gap_first, uint16_t *gap_count)
{
    *gap_first = 0;
    *gap_count = 0;
    if (len > RAOP_JIT_SLOT_BYTES) {
        return JIT_TOO_BIG;
    }
    if (!j->anchored) {
        j->anchored = true;
        j->head = seq;
        j->top = seq;
    }
    if ((int16_t)(seq - j->head) < 0) {
        return JIT_LATE;
    }
    if ((uint16_t)(seq - j->head) >= RAOP_JIT_SLOTS) {
        clear_slots(j);
        j->head = seq;
        j->top = (uint16_t)(seq + 1);
        store(j, seq, data, len);
        return JIT_RESET;
    }
    if (j->full[slot_of(seq)]) {
        return JIT_DUP;
    }
    store(j, seq, data, len);
    if ((int16_t)(seq - j->top) >= 0) {
        if (seq != j->top) {
            *gap_first = j->top;
            *gap_count = (uint16_t)(seq - j->top);
        }
        j->top = (uint16_t)(seq + 1);
    }
    return JIT_STORED;
}

jit_get_t raop_jitter_get(raop_jitter_t *j, uint8_t *out, size_t cap, size_t *len)
{
    *len = 0;
    if (!j->anchored || j->head == j->top) {
        return JIT_EMPTY;
    }
    size_t i = slot_of(j->head);
    j->head++;
    if (!j->full[i] || j->len[i] > cap) {
        j->full[i] = false;
        return JIT_MISSING;
    }
    memcpy(out, j->mem + i * RAOP_JIT_SLOT_BYTES, j->len[i]);
    *len = j->len[i];
    j->full[i] = false;
    return JIT_GOT;
}

uint16_t raop_jitter_span(const raop_jitter_t *j)
{
    return j->anchored ? (uint16_t)(j->top - j->head) : 0;
}

void raop_jitter_flush(raop_jitter_t *j)
{
    clear_slots(j);
    j->anchored = false;
    j->head = 0;
    j->top = 0;
}

void raop_jitter_anchor(raop_jitter_t *j, uint16_t seq)
{
    clear_slots(j);
    j->anchored = true;
    j->head = seq;
    j->top = seq;
}

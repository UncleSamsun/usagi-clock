#ifndef RAOP_PCM_H
#define RAOP_PCM_H

/*
 * AirPlay 소리 처리(순수 C): 스테레오 → 모노, 아이폰 볼륨(dB) → 0..100, 시계 오차 보정.
 * 시계 오차: 아이폰과 시계의 44.1kHz가 조금씩 달라서 버퍼가 천천히 늘거나 준다.
 * 목표(2초)에서 0.25초 넘게 벗어나면 1,152프레임마다 1프레임을 버리거나 한 번 더 낸다(설계 4.3).
 */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RAOP_TARGET_FRAMES 88200
#define RAOP_DRIFT_BAND    11025
#define RAOP_DRIFT_BLOCK   1152
#define RAOP_FRAMES_PER_PACKET 352
#define RAOP_VOLUME_DEFAULT 50

/* (L+R)>>1. mono == stereo(제자리)도 된다 */
void    raop_pcm_to_mono(const int16_t *stereo, size_t frames, int16_t *mono);
/* -144(음소거)나 -30 이하 → 0, 0 이상 → 100, 그 사이 round((dB+30)/30*100) */
uint8_t raop_volume_from_db(float db);
/* 쌓인 프레임 수를 보고 이번 블록에서 -1(1프레임 버림), +1(1프레임 한 번 더), 0 */
int     raop_drift_adjust(int32_t fill_frames);

#ifdef __cplusplus
}
#endif

#endif /* RAOP_PCM_H */

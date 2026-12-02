#ifndef AIRPLAY_H
#define AIRPLAY_H

/*
 * AirPlay 1(RAOP) 스피커 모드(계획 6). 아이폰 제어 센터에서 "치이카와치 (<별명>)"를 고르면
 * 음악이 시계 스피커로 나온다. 알람 소리가 시작되면 오디오 작업이 스트림을 끊고 여기에 알려
 * RTSP 연결을 닫는다(설계 4.5).
 */

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool (*alarm_busy)(void);   /* 알람 회차(미리 알림·울림·스누즈) 중이면 true → 새 접속 거절(453) */
} airplay_hooks_t;

/* net_start 뒤에 부른다. 지터 메모리(PSRAM)·암호 키·UDP 소켓·작업, 오디오 스트림 소스 등록 */
esp_err_t airplay_start(const airplay_hooks_t *hooks);
/* 끄면 광고를 내리고 재생 중이면 끊는다. 다른 작업에서 불러도 된다 */
void      airplay_set_enabled(bool on);
/* "치이카와치 (<nick>)"로 광고 이름을 바꾼다 */
void      airplay_set_name(const char *nick);
/* RECORD 이후 세션이 살아 있고 "쉬는 중"(10초 넘게 패킷 없음)이 아니면 true. 화면 표시용 */
bool      airplay_active(void);
/* 개발용 콘솔: 상태·버퍼·빠진 패킷 수를 로그로 */
void      airplay_print_status(void);

#ifdef __cplusplus
}
#endif

#endif /* AIRPLAY_H */

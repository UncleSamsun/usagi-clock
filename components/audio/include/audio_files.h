#ifndef AUDIO_FILES_H
#define AUDIO_FILES_H

/*
 * SD카드 파일 이름 규칙(순수 C).
 * 테마(클립 세트) /sd/clips/<세트>/: 클립 01_….mp3, 02_….mp3 …와 본 알람 노래 song_….mp3
 * /sd/sounds/<이름>.mp3는 테마에 노래가 없을 때 쓰는 예비 노래 (설계 5.6, 2026-12-01 변경)
 */

#include <stdbool.h>
#include <stddef.h>

#include "audio.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AUDIO_PATH_MAX   128
#define SD_MOUNT_POINT   "/sd"
#define SD_SOUNDS_DIR    "/sd/sounds"
#define SD_CLIPS_DIR     "/sd/clips"
#define CLIPSET_DEFAULT  "usagi"

/* 빈 값, '/', '\\', "..", '.'으로 시작, AUDIO_NAME_MAX 이상 → false */
bool audio_name_ok(const char *name);
/* ".mp3"로 끝남(대소문자 무시). 숨김 파일('.'으로 시작)은 false */
bool audio_is_mp3_name(const char *name);
/* dir + "/" + name. name이 audio_name_ok가 아니거나 n을 넘으면 false, out은 빈 문자열 */
bool audio_path_join(char *out, size_t n, const char *dir, const char *name);
/* 테마 폴더 안의 노래: "song_"으로 시작하는 MP3 */
bool audio_is_theme_song(const char *name);
/* 테마 폴더 안의 클립: MP3이고 노래가 아닌 것 */
bool audio_is_clip_name(const char *name);
/* 이름 배열을 바이트 순(strcmp)으로 정렬 */
void audio_sort_names(char names[][AUDIO_NAME_MAX], size_t count);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_FILES_H */

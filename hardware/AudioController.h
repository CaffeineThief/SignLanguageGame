#ifndef AUDIO_CONTROLLER_H
#define AUDIO_CONTROLLER_H
#include <stdbool.h>

// 오디오 제어는 게임 메인 스레드에서만 호출한다.
bool audio_controller_init(const char *directory);
bool audio_controller_play(const char *id);
bool audio_controller_play_quiz(const char *label);
void audio_controller_stop(void);
int audio_controller_status(void); // 1: 재생 중, 0: 종료, -1: 실패
#endif

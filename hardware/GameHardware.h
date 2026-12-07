#ifndef GAME_HARDWARE_H
#define GAME_HARDWARE_H
#include <stdbool.h>

int setup_hardware(void);
int read_button(int index);
int set_rgb(int red, int green, int blue);
int point_player(int player);
void center_servo(void);
// 0: 목표 펄스 도달, 1: 이동 중, -1: PWM 쓰기 실패.
int update_servo(long long now_ms);
int display_scores(int first, int second, bool visible, long long now_ms);
void cleanup_hardware(void);
#endif

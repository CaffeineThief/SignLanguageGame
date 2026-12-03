#ifndef GAME_HARDWARE_H
#define GAME_HARDWARE_H
#include <stdbool.h>

int setup_hardware(void);
int read_button(int index);
int set_rgb(int red, int green, int blue);
int point_player(int player);
int display_scores(int first, int second, bool visible, long long now_ms);
void cleanup_hardware(void);
#endif

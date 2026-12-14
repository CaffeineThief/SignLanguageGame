#ifndef COMMUNICATION_AI_CLIENT_H
#define COMMUNICATION_AI_CLIENT_H
#include <stdbool.h>

typedef struct {
    char label[32];
    long long turn_id;
    long long captured_ms;
    long long sequence_start_ms;
} AIResult;

// start/stop은 게임 메인 스레드에서 호출한다.
bool ai_client_start(int port);
void ai_client_stop(void);
bool ai_client_is_connected(void);
bool ai_client_is_hand_detected(void);
bool ai_client_pop_result(AIResult *out);
void ai_client_set_turn(long long id, int player, bool active,
                        long long start_ms, long long deadline_ms);
void ai_client_clear_label(void);
#endif

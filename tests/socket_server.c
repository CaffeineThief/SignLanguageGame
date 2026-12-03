#define _POSIX_C_SOURCE 200809L
#include "../communication/AIClient.h"
#include <signal.h>
#include <stdio.h>
#include <time.h>

static volatile sig_atomic_t running = 1;

static void stop(int signal_number) {
    (void)signal_number;
    running = 0;
}

int main(void) {
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    if (!ai_client_start(45873)) {
        fputs("AI 서버 시작 실패: 포트 사용 여부를 확인하세요.\n", stderr);
        return 1;
    }
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    long long start = (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
    ai_client_set_turn(start, 0, true, start, start + 3600000);
    puts("Python 연결 대기: 127.0.0.1:45873 (Ctrl+C: 종료)");
    fflush(stdout);
    while (running) {
        AIResult result;
        if (ai_client_pop_result(&result)) {
            printf("수신 label: %s / turn: %lld\n", result.label, result.turn_id);
            fflush(stdout);
        }
        struct timespec delay = {0, 10000000};
        nanosleep(&delay, NULL);
    }
    ai_client_stop();
    return 0;
}

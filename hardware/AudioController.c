#define _POSIX_C_SOURCE 200809L
#include "AudioController.h"
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

typedef struct {
    const char* id;
    const char* filename;
} SoundEntry;

static const SoundEntry SOUND_TABLE[] = {
    // 공통 신호음 (1개)
    {"problem",    "문제.wav"},

    // 기본 자음 (14개)
    {"ㄱ", "기역.wav"}, {"ㄴ", "니은.wav"}, {"ㄷ", "디귿.wav"},
    {"ㄹ", "리을.wav"}, {"ㅁ", "미음.wav"}, {"ㅂ", "비읍.wav"},
    {"ㅅ", "시옷.wav"}, {"ㅇ", "이응.wav"}, {"ㅈ", "지읒.wav"},
    {"ㅊ", "치읓.wav"}, {"ㅋ", "키읔.wav"}, {"ㅌ", "티읕.wav"},
    {"ㅍ", "피읖.wav"}, {"ㅎ", "히읗.wav"},

    // 모음 (17개)
    {"ㅏ", "아.wav"},   {"ㅑ", "야.wav"},   {"ㅓ", "어.wav"},
    {"ㅕ", "여.wav"},   {"ㅗ", "오.wav"},   {"ㅛ", "요.wav"},
    {"ㅜ", "우.wav"},   {"ㅠ", "유.wav"},   {"ㅡ", "으.wav"},
    {"ㅣ", "이.wav"},   {"ㅐ", "애.wav"},   {"ㅒ", "얘.wav"},
    {"ㅔ", "에.wav"},   {"ㅖ", "예.wav"},   {"ㅢ", "의.wav"},
    {"ㅚ", "외.wav"},   {"ㅟ", "위.wav"},

    // 게임 진행 안내 (6개)
    {"game_start", "게임시작.wav"},
    {"correct",    "정답.wav"},
    {"timeout",    "시간초과.wav"},
    {"pause",      "일시정지.wav"},
    {"win_1p",     "1P승리.wav"},
    {"win_2p",     "2P승리.wav"}
};

static const int SOUND_COUNT = sizeof(SOUND_TABLE) / sizeof(SOUND_TABLE[0]);
static char sound_dir[512] = "audio";
static pid_t audio_pid = -1;

static bool sound_path(const char *id, char *path, size_t size) {
    if (!id) return false;
    for (int i = 0; i < SOUND_COUNT; i++) {
        if (strcmp(id, SOUND_TABLE[i].id) == 0) {
            int n = snprintf(path, size, "%s/%s", sound_dir, SOUND_TABLE[i].filename);
            return n > 0 && (size_t)n < size && access(path, R_OK) == 0;
        }
    }
    return false;
}

bool audio_controller_init(const char *directory) {
    if (!directory) return false;
    int n = snprintf(sound_dir, sizeof(sound_dir), "%s", directory);
    if (n < 0 || (size_t)n >= sizeof(sound_dir)) return false;
    for (int i = 0; i < SOUND_COUNT; i++) {
        char path[1024];
        if (!sound_path(SOUND_TABLE[i].id, path, sizeof(path))) {
            fprintf(stderr, "음원 누락: %s/%s\n", sound_dir, SOUND_TABLE[i].filename);
            return false;
        }
    }
    return true;
}

void audio_controller_stop(void) {
    if (audio_pid <= 0) return;
    kill(audio_pid, SIGKILL);
    while (waitpid(audio_pid, NULL, 0) < 0 && errno == EINTR) {}
    audio_pid = -1;
}

static bool play_files(char *first, char *second) {
    audio_controller_stop();
    char *args[] = {"aplay", "-q", first, second, NULL};
    int error = posix_spawnp(&audio_pid, "aplay", NULL, NULL, args, environ);
    if (error != 0) {
        audio_pid = -1;
        fprintf(stderr, "aplay 실행 실패: %s\n", strerror(error));
        return false;
    }
    return true;
}

bool audio_controller_play(const char *id) {
    char path[1024];
    return sound_path(id, path, sizeof(path)) && play_files(path, NULL);
}

bool audio_controller_play_quiz(const char *label) {
    char first[1024], second[1024];
    return sound_path("problem", first, sizeof(first)) &&
           sound_path(label, second, sizeof(second)) && play_files(first, second);
}

int audio_controller_status(void) {
    if (audio_pid <= 0) return 0;
    int status;
    pid_t result = waitpid(audio_pid, &status, WNOHANG);
    if (result == 0 || (result < 0 && errno == EINTR)) return 1;
    audio_pid = -1;
    if (result < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fputs("음원 재생 실패\n", stderr);
        return -1;
    }
    return 0;
}

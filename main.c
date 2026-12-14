#define _POSIX_C_SOURCE 200809L
#include <stdio.h>   // 입출력
#include <stdlib.h>  // 난수 생성
#include <stdbool.h>
#include <string.h>
#include <time.h>    // 시간 측정용
#include <signal.h>
#include "hardware/GameHardware.h"
#include "hardware/AudioController.h"
#include "communication/AIClient.h"

#define TURN_TIME_MS 15000
#define MAX_ROUNDS 15
#define WIN_SCORE 5
#define DEBOUNCE_MS 30
#define LONG_PRESS_MS 1000
#define ORANGE_BLINK_PERIOD_MS 1000
#define GREEN_FLASH_MS 180
#define GREEN_FLASH_COUNT 2
#define GREEN_FLASH_DURATION_MS (2 * GREEN_FLASH_COUNT * GREEN_FLASH_MS)
#define GREEN_SOLID_HOLD_MS 500
#define GREEN_FEEDBACK_MIN_MS (GREEN_FLASH_DURATION_MS + GREEN_SOLID_HOLD_MS)

enum GameState { IDLE, STARTING, ASKING, PLAYING, FEEDBACK, PAUSED, FINISHED };
int gameState = IDLE;
int stateBeforePause = IDLE;
int currentPlayer = 0;
int score[2] = {0, 0};
int completedTurns = 0;
bool turnFinished = true;
bool deuce = false;
bool correctFeedback = false;
int exitStatus = 0;
volatile sig_atomic_t running = 1;
long long correctFeedbackAt = 0;
static int displayedRed = -1;
static int displayedGreen = -1;
static int displayedBlue = -1;

const char *answer = NULL;
const char *questions[] = {
    "ㄱ", "ㄴ", "ㄷ", "ㄹ", "ㅁ", "ㅂ", "ㅅ", "ㅇ", "ㅈ", "ㅊ", "ㅋ", "ㅌ", "ㅍ", "ㅎ",
    "ㅏ", "ㅑ", "ㅓ", "ㅕ", "ㅗ", "ㅛ", "ㅜ", "ㅠ", "ㅡ", "ㅣ",
    "ㅐ", "ㅒ", "ㅔ", "ㅖ", "ㅢ", "ㅚ", "ㅟ"
};
long long turnId = 0;
long long turnStart = 0;
long long turnDeadline = 0;
long long remainingTime = TURN_TIME_MS;

long long currentTime(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

void stopProgram(int signalNumber) {
    (void)signalNumber;
    running = 0;
}

void emergencyStop(void) {
    puts("비상 정지: 프로그램과 하드웨어를 종료합니다.");
    running = 0;
}

void checkOutput(bool success) {
    if (!success) {
        fputs("장치 제어 실패: 게임을 종료합니다.\n", stderr);
        exitStatus = 1;
        running = 0;
    }
}

void updateStatusLed(void) {
    int red, green, blue;
    long long now = currentTime();
    if (!ai_client_is_connected()) {
        red = 100;
        green = blue = 0;
    } else if (gameState == PAUSED) {
        red = green = blue = 25;
    } else if (correctFeedback) {
        long long elapsed = now - correctFeedbackAt;
        bool flashOn = elapsed < GREEN_FLASH_DURATION_MS
            && (elapsed / GREEN_FLASH_MS) % 2 == 0;
        red = blue = 0;
        green = flashOn || elapsed >= GREEN_FLASH_DURATION_MS ? 100 : 0;
    } else if (gameState == PLAYING) {
        red = 100;
        green = ((now / (ORANGE_BLINK_PERIOD_MS / 2)) % 2 == 0) ? 45 : 0;
        blue = 0;
    } else {
        red = green = 100;
        blue = 0;
    }

    if (red != displayedRed || green != displayedGreen || blue != displayedBlue) {
        bool success = set_rgb(red, green, blue) == 0;
        checkOutput(success);
        if (success) {
            displayedRed = red;
            displayedGreen = green;
            displayedBlue = blue;
        }
    }
}

void disableRecognition(void) {
    ++turnId;
    ai_client_set_turn(turnId, currentPlayer, false, 0, 0);
}

void resetGame(void) {
    disableRecognition();
    audio_controller_stop();
    center_servo();
    score[0] = score[1] = 0;
    completedTurns = 0;
    deuce = false;
    answer = NULL;
    turnFinished = true;
    correctFeedback = false;
    gameState = IDLE;
    remainingTime = TURN_TIME_MS;
}

void startGame(void) {
    if (gameState != IDLE && gameState != FINISHED) return;
    if (!ai_client_is_connected()) {
        puts("Python AI 연결 후 시작하세요.");
        return;
    }
    resetGame();
    currentPlayer = rand() % 2;
    gameState = STARTING;
    printf("%dP부터 시작\n", currentPlayer + 1);
    checkOutput(audio_controller_play("game_start"));
}

void askQuestion(void) {
    int count = sizeof(questions) / sizeof(questions[0]);
    int index = rand() % count;
    answer = questions[index];
    turnFinished = false;
    remainingTime = TURN_TIME_MS;
    correctFeedback = false;
    gameState = ASKING;
    disableRecognition();
    checkOutput(point_player(currentPlayer) == 0);
    printf("%d라운드 / %dP 문제: %s%s\n", completedTurns / 2 + 1,
           currentPlayer + 1, answer, deuce ? " (듀스)" : "");
    checkOutput(audio_controller_play_quiz(answer));
}

void beginAnswer(void) {
    turnStart = currentTime();
    turnDeadline = turnStart + remainingTime;
    gameState = PLAYING;
    ++turnId;
    ai_client_set_turn(turnId, currentPlayer, true, turnStart, turnDeadline);
}

void finishTurn(const char *sound) {
    if (turnFinished) return;
    turnFinished = true;
    ++completedTurns;
    gameState = FEEDBACK;
    disableRecognition();
    audio_controller_stop();
    if (sound != NULL) checkOutput(audio_controller_play(sound));
}

bool judgeAnswer(const char *label) {
    if (gameState != PLAYING || turnFinished || label == NULL || answer == NULL
        || currentTime() >= turnDeadline) return false;
    if (strcmp(label, answer) != 0) return false;
    ++score[currentPlayer];
    correctFeedback = true;
    correctFeedbackAt = currentTime();
    printf("정답! 1P: %d / 2P: %d\n", score[0], score[1]);
    finishTurn("correct");
    return true;
}

void changeTurn(void) {
    currentPlayer = 1 - currentPlayer;
}

bool isGameFinished(void) {
    if (deuce) return abs(score[0] - score[1]) >= 2;
    if (score[0] >= WIN_SCORE || score[1] >= WIN_SCORE) return true;
    if (completedTurns >= MAX_ROUNDS * 2) {
        if (score[0] != score[1]) return true;
        deuce = true;
        puts("듀스: 2점 차가 나면 종료합니다.");
    }
    return false;
}

void showResult(void) {
    gameState = FINISHED;
    turnFinished = true;
    disableRecognition();
    printf("최종 점수 1P: %d / 2P: %d\n", score[0], score[1]);
    if (score[0] == score[1]) {
        puts("동점");
    } else {
        int winner = score[0] > score[1] ? 1 : 2;
        printf("%dP 승리\n", winner);
        checkOutput(audio_controller_play(winner == 1 ? "win_1p" : "win_2p"));
    }
}

void pauseGame(void) {
    if (gameState == IDLE || gameState == FINISHED || gameState == PAUSED) return;
    stateBeforePause = gameState;
    if (gameState == PLAYING) {
        remainingTime = turnDeadline - currentTime();
        if (remainingTime < 0) remainingTime = 0;
    }
    gameState = PAUSED;
    disableRecognition();
    audio_controller_stop();
    checkOutput(audio_controller_play("pause"));
    puts("일시정지: 초록 버튼으로 재개");
}

void resumeGame(void) {
    if (gameState != PAUSED || !ai_client_is_connected()) return;
    audio_controller_stop();
    gameState = stateBeforePause;
    if (gameState == PLAYING) {
        beginAnswer();
    } else if (gameState == ASKING) {
        checkOutput(audio_controller_play_quiz(answer));
    } else {
        if (gameState == STARTING) checkOutput(audio_controller_play("game_start"));
    }
}

void handleButton(int button, bool longPress) {
    if (button == 0) {
        if (longPress) {
            resetGame();
            puts("시작 대기: 초록 버튼을 누르세요.");
        } else if (gameState == PAUSED) resumeGame();
        else if (gameState == IDLE || gameState == FINISHED) startGame();
        else pauseGame();
    } else if (button == 1 && (gameState == PLAYING || gameState == ASKING)) {
        if (longPress) finishTurn(NULL);
        else checkOutput(audio_controller_play_quiz(answer));
    } else if (button == 2) {
        emergencyStop();
    }
}

void readButtons(void) {
    static int rawBefore[3] = {-1, -1, -1};
    static int stable[3] = {-1, -1, -1};
    static bool longHandled[3] = {true, true, true};
    static long long changedAt[3] = {0}, pressedAt[3] = {0};
    long long now = currentTime();
    // 비상정지 버튼부터 검사한다.
    for (int button = 2; button >= 0; --button) {
        int raw = read_button(button);
        if (raw != 0 && raw != 1) {
            checkOutput(false);
            return;
        }
        if (raw != rawBefore[button]) {
            rawBefore[button] = raw;
            changedAt[button] = now;
        }
        if (raw != stable[button] && now - changedAt[button] >= DEBOUNCE_MS) {
            bool initial = stable[button] == -1;
            stable[button] = raw;
            // 게임 조작 버튼은 실행 때 이미 눌려 있으면 떼어도 동작하지 않는다.
            if (initial) {
                if (button == 2 && raw == 0) {
                    emergencyStop();
                    return;
                }
                if (button == 0 && raw == 0)
                    puts("시작 버튼이 눌림 상태입니다. 뗀 뒤 다시 누르세요.");
                continue;
            }
            if (raw == 0) {
                pressedAt[button] = now;
                longHandled[button] = false;
                if (button == 2) {
                    handleButton(button, false);
                    return;
                }
            } else if (button != 2 && !longHandled[button] && stable[2] != 0) {
                handleButton(button, false);
            }
        }
        if (button != 2 && stable[button] == 0 && !longHandled[button]
            && now - pressedAt[button] >= LONG_PRESS_MS) {
            longHandled[button] = true;
            if (stable[2] != 0 || button == 0) handleButton(button, true);
        }
    }
}

void updateGame(void) {
    int servoStatus = update_servo(currentTime());
    int audioStatus = audio_controller_status();
    if (servoStatus < 0 || audioStatus < 0) {
        checkOutput(false);
        return;
    }
    if (gameState != IDLE && gameState != FINISHED && gameState != PAUSED
        && !ai_client_is_connected()) {
        puts("AI 연결이 끊겨 일시정지합니다.");
        pauseGame();
        return;
    }
    if (gameState == STARTING && audioStatus == 0 && servoStatus == 0) askQuestion();
    else if (gameState == ASKING && audioStatus == 0 && servoStatus == 0) beginAnswer();
    else if (gameState == FEEDBACK && audioStatus == 0
             && (!correctFeedback
                 || currentTime() - correctFeedbackAt >= GREEN_FEEDBACK_MIN_MS)) {
        if (isGameFinished()) showResult();
        else {
            changeTurn();
            askQuestion();
        }
    } else if (gameState == PLAYING) {
        long long now = currentTime();
        if (now >= turnDeadline) {
            puts("시간 초과");
            finishTurn("timeout");
            return;
        }
        AIResult result;
        if (ai_client_pop_result(&result) && result.turn_id == turnId
            && result.sequence_start_ms >= turnStart
            && result.captured_ms >= result.sequence_start_ms
            && result.captured_ms < turnDeadline && result.captured_ms <= now) {
            judgeAnswer(result.label);
        }
    }
}

int main(void) {
    srand((unsigned int)time(NULL));
    turnId = currentTime();
    signal(SIGINT, stopProgram);
    signal(SIGTERM, stopProgram);
    if (setup_hardware() < 0) return 1;
    if (!audio_controller_init("audio") || !ai_client_start(45873)) {
        fputs("음원 또는 AI 서버 초기화 실패\n", stderr);
        cleanup_hardware();
        return 1;
    }
    resetGame();
    puts("시작 대기: 초록 버튼을 누르세요.");
    while (running) {
        readButtons();
        if (!running) break;
        updateGame();
        if (!running) break;
        long long now = currentTime();
        updateStatusLed();
        if (!running) break;
        bool visible = gameState != FINISHED || (now / 500) % 2 == 0;
        checkOutput(display_scores(score[0], score[1], visible, now) == 0);
        struct timespec delay = {0, 1000000};
        nanosleep(&delay, NULL);
    }
    ai_client_stop();
    audio_controller_stop();
    cleanup_hardware();
    return exitStatus;
}

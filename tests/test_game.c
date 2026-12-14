#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <time.h>

static long long fakeNow = 100000;
static int fakeClock(clockid_t clock, struct timespec *out) {
    (void)clock;
    out->tv_sec = fakeNow / 1000;
    out->tv_nsec = (fakeNow % 1000) * 1000000;
    return 0;
}
#define clock_gettime fakeClock
#define main gameProgramMain
#include "../main.c"
#undef main
#undef clock_gettime

static bool connected = true, handDetected = false, pending = false;
static int audioStatus = 0, rawButtons[3] = {1, 1, 1};
static AIResult incoming;
static long long publishedId;
static bool publishedActive;
static int lastRed, lastGreen, lastBlue;
static int servoStatus, servoTarget;

int setup_hardware(void) { return 0; }
int read_button(int i) { return rawButtons[i]; }
int set_rgb(int r, int g, int b) { lastRed = r; lastGreen = g; lastBlue = b; return 0; }
int point_player(int p) { assert(p == 0 || p == 1); servoTarget = p; return 0; }
void center_servo(void) { servoTarget = -1; }
int update_servo(long long now) { assert(now == fakeNow); return servoStatus; }
int display_scores(int a, int b, bool visible, long long now) {
    (void)a; (void)b; (void)visible; (void)now; return 0;
}
void cleanup_hardware(void) {}
bool audio_controller_init(const char *dir) { return dir != NULL; }
bool audio_controller_play(const char *id) { assert(id); audioStatus = 1; return true; }
bool audio_controller_play_quiz(const char *label) { assert(label); audioStatus = 1; return true; }
void audio_controller_stop(void) { audioStatus = 0; }
int audio_controller_status(void) { return audioStatus; }
bool ai_client_start(int port) { return port > 0; }
void ai_client_stop(void) {}
bool ai_client_is_connected(void) { return connected; }
bool ai_client_is_hand_detected(void) { return handDetected; }
void ai_client_clear_label(void) { pending = false; }
void ai_client_set_turn(long long id, int player, bool active, long long start, long long deadline) {
    (void)player; (void)start; (void)deadline;
    publishedId = id; publishedActive = active; pending = false;
}
bool ai_client_pop_result(AIResult *out) {
    if (!pending) return false;
    *out = incoming; pending = false; return true;
}

static void finishAudio(void) {
    audioStatus = 0;
    if (gameState == FEEDBACK && correctFeedback)
        fakeNow = correctFeedbackAt + CORRECT_FEEDBACK_MIN_MS;
    updateGame();
}
static void freshGame(void) {
    fakeNow += 100000;
    connected = true; running = 1; exitStatus = 0;
    servoStatus = 0;
    resetGame(); startGame();
    assert(gameState == STARTING);
    finishAudio();
    assert(gameState == ASKING && !publishedActive);
    fakeNow += 3000;
    finishAudio();
    assert(gameState == PLAYING && turnDeadline == fakeNow + 15000);
    assert(publishedActive && publishedId == turnId);
}

static void deliver(long long id, long long capture, long long first) {
    snprintf(incoming.label, sizeof(incoming.label), "%s", answer);
    incoming.turn_id = id; incoming.captured_ms = capture;
    incoming.sequence_start_ms = first; pending = true;
    updateGame();
}

static void buttonEdge(int index, int value) {
    rawButtons[index] = value; readButtons();
    fakeNow += DEBOUNCE_MS; readButtons();
}

static void assertEmergencyStopsInState(int state) {
    gameState = state;
    running = 1;
    buttonEdge(2, 0);
    assert(!running && gameState == state);
    buttonEdge(2, 1);
}

int main(void) {
    resetGame();
    buttonEdge(0, 0);
    fakeNow += LONG_PRESS_MS; readButtons();
    assert(gameState == IDLE && audioStatus == 0);
    buttonEdge(0, 1);
    assert(gameState == IDLE && audioStatus == 0);
    buttonEdge(0, 0); buttonEdge(0, 1);
    assert(gameState == STARTING && audioStatus == 1);
    assert(servoTarget == -1);
    finishAudio();
    assert(gameState == ASKING && servoTarget == currentPlayer);
    servoStatus = 1;
    finishAudio();
    assert(gameState == ASKING && !publishedActive);
    fakeNow += 500;
    servoStatus = 0;
    updateGame();
    assert(gameState == PLAYING && turnDeadline == fakeNow + TURN_TIME_MS);

    freshGame();
    int first = currentPlayer;
    assert(!judgeAnswer("오답") && score[first] == 0);
    deliver(turnId - 1, fakeNow, fakeNow);
    assert(score[first] == 0);
    deliver(turnId, fakeNow, turnStart - 1);
    assert(score[first] == 0);
    deliver(turnId, fakeNow + 1, fakeNow);
    assert(score[first] == 0);
    deliver(turnId, fakeNow, fakeNow);
    assert(score[first] == 1 && completedTurns == 1 && !publishedActive);
    assert(correctFeedback);
    updateStatusLed();
    assert(lastRed == 0 && lastGreen == 0 && lastBlue == 100);
    assert(!judgeAnswer(answer));
    finishAudio();
    assert(currentPlayer == 1 - first && gameState == ASKING);
    finishAudio();
    fakeNow = turnDeadline;
    assert(!judgeAnswer(answer));
    updateGame();
    assert(gameState == FEEDBACK && completedTurns == 2 && score[1 - first] == 0);

    freshGame();
    fakeNow += 4000;
    long long oldId = turnId;
    pauseGame();
    assert(gameState == PAUSED && remainingTime == 11000 && !publishedActive);
    updateStatusLed();
    assert(lastRed == 25 && lastGreen == 25 && lastBlue == 25);
    fakeNow += 60000;
    resumeGame();
    assert(gameState == PLAYING && turnDeadline == fakeNow + 11000 && turnId != oldId);
    deliver(oldId, fakeNow, fakeNow);
    assert(score[0] == 0 && score[1] == 0);
    connected = false; updateGame();
    assert(gameState == PAUSED);
    resumeGame(); assert(gameState == PAUSED);
    connected = true; resumeGame(); assert(gameState == PLAYING);
    long long deadline = turnDeadline;
    handleButton(1, false);
    assert(turnDeadline == deadline && gameState == PLAYING); // 다시 듣기는 시간 연장 없음.
    handleButton(1, true);
    assert(completedTurns == 1 && gameState == FEEDBACK);

    freshGame();
    first = currentPlayer;
    for (int i = 0; i < 5; ++i) {
        assert(judgeAnswer(answer)); finishAudio();
        if (i == 4) break;
        finishAudio();
        fakeNow = turnDeadline; updateGame(); finishAudio(); finishAudio();
    }
    assert(gameState == FINISHED && score[first] == 5 && score[1 - first] == 0);

    freshGame();
    for (int i = 0; i < 30; ++i) {
        fakeNow = turnDeadline; updateGame(); finishAudio();
        if (i < 29) assert(!deuce);
        finishAudio();
    }
    assert(deuce && completedTurns == 30 && gameState == PLAYING);
    assert(judgeAnswer(answer)); finishAudio(); finishAudio();
    assert(gameState == PLAYING); // 듀스 1점 차로는 끝나지 않는다.
    fakeNow = turnDeadline; updateGame(); finishAudio(); finishAudio();
    assert(judgeAnswer(answer)); finishAudio();
    assert(gameState == FINISHED);

    freshGame();
    score[0] = 3; score[1] = 2; completedTurns = 29;
    fakeNow = turnDeadline; updateGame(); finishAudio();
    assert(gameState == FINISHED && completedTurns == 30);

    freshGame();
    score[0] = 10; score[1] = 9; deuce = true;
    assert(!isGameFinished());
    score[0] = 11; assert(isGameFinished());
    assertEmergencyStopsInState(PLAYING);
    assertEmergencyStopsInState(PAUSED);
    assertEmergencyStopsInState(FINISHED);
    assertEmergencyStopsInState(IDLE);

    running = 1;
    freshGame();
    buttonEdge(0, 0);
    fakeNow += LONG_PRESS_MS; readButtons();
    assert(gameState == IDLE && score[0] == 0 && score[1] == 0);
    assert(servoTarget == -1);
    buttonEdge(0, 1);
    assert(gameState == IDLE); // 길게 누른 뒤 해제 시 시작하지 않는다.

    connected = false;
    handDetected = false;
    gameState = IDLE;
    correctFeedback = false;
    updateStatusLed();
    assert(lastRed == 100 && lastGreen == 0 && lastBlue == 0);
    connected = true;
    updateStatusLed();
    assert(lastRed == 100 && lastGreen == 100 && lastBlue == 0);

    gameState = PLAYING;
    fakeNow = 200000;
    updateStatusLed();
    assert(lastRed == 100 && lastGreen == 100 && lastBlue == 0);
    handDetected = true;
    updateStatusLed();
    assert(lastRed == 0 && lastGreen == 100 && lastBlue == 0);
    fakeNow += GREEN_BLINK_PERIOD_MS / 2;
    updateStatusLed();
    assert(lastRed == 0 && lastGreen == 0 && lastBlue == 0);
    handDetected = false;
    updateStatusLed();
    assert(lastRed == 100 && lastGreen == 100 && lastBlue == 0);

    gameState = PAUSED;
    updateStatusLed();
    assert(lastRed == 25 && lastGreen == 25 && lastBlue == 25);

    gameState = FEEDBACK;
    correctFeedback = true;
    correctFeedbackAt = fakeNow;
    updateStatusLed();
    assert(lastRed == 0 && lastGreen == 0 && lastBlue == 100);
    fakeNow += GREEN_BLINK_PERIOD_MS / 2;
    updateStatusLed();
    assert(lastRed == 0 && lastGreen == 0 && lastBlue == 100);

    freshGame();
    audioStatus = -1; updateGame();
    assert(!running && exitStatus == 1);
    puts("게임 상태·시간·턴·점수·버튼 검사 통과");
}

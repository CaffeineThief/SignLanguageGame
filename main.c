#include <stdio.h>   // 입출력
#include <stdlib.h>  // 난수 생성
#include <stdbool.h>
#include <time.h>    // 시간 측정용

int currentPlayer = 2;
int score[2] = {0, 0};
bool turnFinished = false;

const char *answer = "";
const char *questions[] = {"ㄱ", "ㄴ", "ㄷ"};
struct timespec turnStart;

void startGame(void) {
    // TODO: 시작 입력을 받으면 게임 초기화
    score[0] = score[1] = 0;
    currentPlayer = rand() % 2;
    answer = NULL;
    turnFinished = true;

    printf("%dP부터 시작\n", currentPlayer + 1);
}

void askQuestion(void) {
    // TODO: 문제 선택 및 출제
    int count = sizeof(questions) / sizeof(questions[0]);
    int index = rand() % count;

    answer = questions[index];
    turnFinished = false;

    printf("%dP 문제: %s\n", currentPlayer + 1, answer);
    // TODO: 문제 음원 재생 및 15초 타이머 시작
}

bool judgeAnswer(const char *label) {
    if (label == NULL || answer == NULL || turnFinished) {
        return false;
    }

    if (strcmp(label, answer) != 0) {
        return false;
    }

    score[currentPlayer]++;
    turnFinished = true;

    printf("정답!\n");
    return true;
}

void changeTurn(void) {
    currentPlayer = 1 - currentPlayer;
}

void showResult(void) {
    printf("1P: %d / 2P: %d\n", score[0], score[1]);

    if (score[0] == score[1]) {
        printf("동점\n");
    } else {
        int winner = score[0] > score[1] ? 1 : 2;
        printf("%dP 승리\n", winner);
    }
}

int main(void) {
    srand((unsigned int)time(NULL));

    // TODO: 시작 입력을 받으면 startGame(), askQuestion() 호출
    // TODO: JSON에서 label을 추출해 judgeAnswer(label)에 전달
    // TODO: 정답 또는 시간 초과 후 종료 조건 확인 및 턴 교대
    // TODO: 경기 종료 시 showResult() 호출

    return 0;
}

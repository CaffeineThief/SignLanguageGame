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
    printf("%dP부터 시작", currentPlayer + 1);
}

void askQuestion(void) {
    // TODO: 문제 선택 및 출제
}

void judgeAnswer(void) {
    // TODO: 인식 결과와 정답 비교, 점수 반영
}

void changeTurn(void) {
    // TODO: 상대 플레이어로 턴 교대
    if(turnFinished == true) {
        turnFinished = false;
        currentPlayer = currentPlayer - 1;
    }
}

void showResult(void) {
    // TODO: 최종 점수 집계 및 결과 출력
}

int main(void) {
    srand((unsigned int)time(NULL));
    // TODO: 시작 입력 대기 및 게임 진행 흐름 연결
    return 0;
}

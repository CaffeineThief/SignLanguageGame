
#include <stdio.h>
#include <wiringPi.h>

#define BUTTON1 17 // 게임 시작/일시정지/게임 종료
#define BUTTON2 27 // 다시듣기/턴넘기기
#define BUTTON3 22 // 즉시 정지(비상정지)

int main(void)
{
    // BCM GPIO 번호 체계 사용
    if (wiringPiSetupGpio() == -1)
    {
        printf("WiringPi initialization failed!\n");
        return 1;
    }

    // GPIO 입력 모드 설정
    pinMode(BUTTON1, INPUT);
    pinMode(BUTTON2, INPUT);
    pinMode(BUTTON3, INPUT);

    // 내부 Pull-up 저항 활성화
    pullUpDnControl(BUTTON1, PUD_UP);
    pullUpDnControl(BUTTON2, PUD_UP);
    pullUpDnControl(BUTTON3, PUD_UP);

    printf("버튼 테스트 시작!\n");

    int previous[3] = {HIGH, HIGH, HIGH};
    int pins[3] = {BUTTON1, BUTTON2, BUTTON3};

    while (1)
    {
        for (int i = 0; i < 3; i++)
        {
            int current = digitalRead(pins[i]);

            // HIGH -> LOW : 버튼을 누른 순간
            if (previous[i] == HIGH && current == LOW)
            {
                printf("Button %d Pressed!\n", i + 1);
            }

            previous[i] = current;
        }

        delay(10);
    }

    return 0;
}

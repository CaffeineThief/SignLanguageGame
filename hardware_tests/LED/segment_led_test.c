
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <lgpio.h>

// =====================================
// 1. GPIO 설정 (BCM 번호)
// =====================================

// SN74HC595N
#define DATA_PIN  25  // SER , 파란색 선
#define LATCH_PIN 24  // RCLK , 주황색 선
#define CLOCK_PIN 23  // SRCLK , 노란색 선

// 420564L 자리 선택
#define DIGIT1_PIN 26
#define DIGIT4_PIN 16

// 자리 선택: 공통 캐소드이므로 LOW = ON
#define DIGIT_ON  0
#define DIGIT_OFF 1

// 멀티플렉싱 유지 시간
#define DISPLAY_DELAY_US 2000

// =====================================
// 2. 7-Segment 숫자 패턴
// =====================================

// bit 0 = A
// bit 1 = B
// bit 2 = C
// bit 3 = D
// bit 4 = E
// bit 5 = F
// bit 6 = G
// bit 7 = DP

static const unsigned char digit_pattern[10] = {
    0x3F, // 0
    0x06, // 1
    0x5B, // 2
    0x4F, // 3
    0x66, // 4
    0x6D, // 5
    0x7D, // 6
    0x07, // 7
    0x7F, // 8
    0x6F  // 9
};

static volatile sig_atomic_t running = 1;
static int gpio_handle = -1;

// =====================================
// 3. 종료 신호 처리
// =====================================

void handle_signal(int signal_number)
{
    (void)signal_number;
    running = 0;
}

// =====================================
// 4. GPIO 초기화
// =====================================

int setup_gpio(void)
{
    // Raspberry Pi 5는 gpiochip4,
    // Raspberry Pi 4 이하는 보통 gpiochip0
    gpio_handle = lgGpiochipOpen(4);

    if (gpio_handle < 0) {
        gpio_handle = lgGpiochipOpen(0);
    }

    if (gpio_handle < 0) {
        printf("GPIO CHIP 연결 실패\n");
        return -1;
    }

    // 74HC595 제어 핀
    if (lgGpioClaimOutput(gpio_handle, 0, DATA_PIN, 0) < 0 ||
        lgGpioClaimOutput(gpio_handle, 0, LATCH_PIN, 0) < 0 ||
        lgGpioClaimOutput(gpio_handle, 0, CLOCK_PIN, 0) < 0) {
        printf("74HC595 GPIO 설정 실패\n");
        return -1;
    }

    int result1, result4;

    result1 = lgGpioClaimOutput(
        gpio_handle, 0, DIGIT1_PIN, DIGIT_OFF
    );

    printf("DIGIT1 GPIO %d 결과: %d\n",
        DIGIT1_PIN, result1);

    result4 = lgGpioClaimOutput(
        gpio_handle, 0, DIGIT4_PIN, DIGIT_OFF
    );

    printf("DIGIT4 GPIO %d 결과: %d\n",
        DIGIT4_PIN, result4);

    if (result1 < 0 || result4 < 0) {
        printf("자리 선택 GPIO 설정 실패\n");
        return -1;
    }

    printf("GPIO 초기화 완료\n");
    return 0;
}

// =====================================
// 5. 74HC595 데이터 전송
// =====================================

void shift_out(unsigned char data)
{
    lgGpioWrite(gpio_handle, LATCH_PIN, 0);

    // MSB부터 전송
    // 마지막 전송 비트가 QA(bit 0)에 위치
    for (int i = 7; i >= 0; i--) {

        lgGpioWrite(gpio_handle, CLOCK_PIN, 0);

        lgGpioWrite(
            gpio_handle,
            DATA_PIN,
            (data >> i) & 0x01
        );

        lgGpioWrite(gpio_handle, CLOCK_PIN, 1);
    }

    // 출력 레지스터에 데이터 반영
    lgGpioWrite(gpio_handle, LATCH_PIN, 1);
    lgGpioWrite(gpio_handle, LATCH_PIN, 0);
}

// =====================================
// 6. 모든 사용 자릿수 끄기
// =====================================

void all_digits_off(void)
{
    lgGpioWrite(gpio_handle, DIGIT1_PIN, DIGIT_OFF);
    lgGpioWrite(gpio_handle, DIGIT4_PIN, DIGIT_OFF);
}

// =====================================
// 7. 한 자리 숫자 출력
// =====================================

void display_digit(int gpio_pin, int number)
{
    if (number < 0 || number > 9)
        return;

    // 다른 자리에서 전류가 흐르지 않도록 차단
    all_digits_off();

    // 세그먼트 패턴 전송
    shift_out(digit_pattern[number]);

    // 해당 자리 활성화
    lgGpioWrite(gpio_handle, gpio_pin, DIGIT_ON);

    usleep(DISPLAY_DELAY_US);

    // 자리 비활성화
    lgGpioWrite(gpio_handle, gpio_pin, DIGIT_OFF);
}
// =====================================
// 8. 플레이어 점수 표시
// =====================================

void display_scores(int player1, int player2)
{
    // 첫 번째 자리: 플레이어 1
    display_digit(DIGIT1_PIN, player1);

    // 네 번째 자리: 플레이어 2
    display_digit(DIGIT4_PIN, player2);
}

// =====================================
// 9. GPIO 종료
// =====================================

void cleanup_gpio(void)
{
    if (gpio_handle >= 0) {

        all_digits_off();

        // 세그먼트 모두 끄기
        shift_out(0x00);

        lgGpiochipClose(gpio_handle);
        gpio_handle = -1;
    }

    printf("\n디스플레이 종료\n");
}

// =====================================
// 10. Main
// =====================================

int main(int argc, char *argv[])
{
    int player1 = 4;
    int player2 = 2;

    // 실행 인자로 점수 입력 가능
    if (argc == 3) {
        char *end1;
        char *end2;

        long p1 = strtol(argv[1], &end1, 10);
        long p2 = strtol(argv[2], &end2, 10);

        if (*end1 != '\0' || *end2 != '\0' ||
            p1 < 0 || p1 > 9 ||
            p2 < 0 || p2 > 9) {

            printf("사용법: %s [0~9] [0~9]\n", argv[0]);
            return 1;
        }

        player1 = (int)p1;
        player2 = (int)p2;
    }
    else if (argc != 1) {
        printf("사용법: %s [플레이어1 점수] [플레이어2 점수]\n",
               argv[0]);
        return 1;
    }

    signal(SIGINT, handle_signal);

    if (setup_gpio() < 0) {
        cleanup_gpio();
        return 1;
    }

    printf("플레이어 1: %d점\n", player1);
    printf("플레이어 2: %d점\n", player2);
    printf("표시 종료: Ctrl + C\n");

    // 멀티플렉싱 반복
    while (running) {
        display_scores(player1, player2);
    }

    cleanup_gpio();

    return 0;
}
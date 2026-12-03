
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lgpio.h>

#define SERVO_GPIO 18
#define SERVO_FREQ 50
#define GPIO_CHIP 0

#define POS_LEFT   700
#define POS_CENTER 1500
#define POS_RIGHT 2300

int setServo(int handle, int pulseWidth)
{
    int result = lgTxServo(
        handle,
        SERVO_GPIO,
        pulseWidth,
        SERVO_FREQ,
        0,
        0
    );

    if (result < 0)
    {
        printf("Servo control error: %s\n",
               lguErrorText(result));
        return -1;
    }

    printf("Pulse: %d us\n", pulseWidth);
    return 0;
}

int main(void)
{
    int handle;
    char input[32];

    printf("===== SG90 SERVO TEST =====\n");

    // GPIO 컨트롤러 열기
    handle = lgGpiochipOpen(GPIO_CHIP);

    if (handle < 0)
    {
        printf("GPIO initialization failed: %s\n",
               lguErrorText(handle));
        return 1;
    }

    // GPIO 출력 초기화
    int result = lgGpioClaimOutput(
        handle,
        0,
        SERVO_GPIO,
        0
    );

    if (result < 0)
    {
        printf("GPIO claim failed: %s\n",
               lguErrorText(result));
        lgGpiochipClose(handle);
        return 1;
    }

    printf("\n");
    printf("1. LEFT\n");
    printf("2. CENTER\n");
    printf("3. RIGHT\n");
    printf("4. SWEEP TEST\n");
    printf("0. STOP SERVO\n");
    printf("q. EXIT\n");

    while (1)
    {
        printf("\nSelect: ");

        if (fgets(input, sizeof(input), stdin) == NULL)
            break;

        switch (input[0])
        {
            case '1':
                setServo(handle, POS_LEFT);
                break;

            case '2':
                setServo(handle, POS_CENTER);
                break;

            case '3':
                setServo(handle, POS_RIGHT);
                break;

            case '4':
                printf("Sweep test started\n");

                setServo(handle, POS_LEFT);
                lguSleep(1.0);

                setServo(handle, POS_CENTER);
                lguSleep(1.0);

                setServo(handle, POS_RIGHT);
                lguSleep(1.0);

                setServo(handle, POS_CENTER);
                lguSleep(1.0);
                break;

            case '0':
                lgTxServo(
                    handle,
                    SERVO_GPIO,
                    0,
                    SERVO_FREQ,
                    0,
                    0
                );

                printf("Servo signal stopped.\n");
                break;

            case 'q':
            case 'Q':
                goto EXIT;
            
            default:
                printf("Invalid input!\n");
                break;
        }
    }

EXIT:
    // 중앙 위치로 이동한 후 PWM 정지
    setServo(handle, POS_CENTER);
    lguSleep(0.5);

    lgTxServo(handle, SERVO_GPIO, 0, SERVO_FREQ, 0, 0);

    lgGpiochipClose(handle);

    printf("Servo test terminated.\n");

    return 0;
}

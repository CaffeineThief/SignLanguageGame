
#include <stdio.h>
#include <wiringPi.h>
#include <softPwm.h>

#define PIN_R 13
#define PIN_B 6
#define PIN_G 5

// Common Anode: 밝기 0~100
// GPIO 출력은 반대로 변환
void setRGB(int r, int g, int b)
{
    softPwmWrite(PIN_R, 100 - r);
    softPwmWrite(PIN_G, 100 - g);
    softPwmWrite(PIN_B, 100 - b);
}

int main(void)
{
    if (wiringPiSetupGpio() == -1)
    {
        printf("GPIO initialization failed!\n");
        return 1;
    }

    // PWM 초기화 (초기 상태: OFF)
    if (softPwmCreate(PIN_R, 100, 100) < 0 ||
        softPwmCreate(PIN_G, 100, 100) < 0 ||
        softPwmCreate(PIN_B, 100, 100) < 0)
    {
        printf("PWM initialization failed!\n");
        return 1;
    }

    printf("\n===== RGB LED TEST =====\n");

    char choice;

    while (1)
    {
        printf("\n");
        printf("1. RED\n");
        printf("2. GREEN\n");
        printf("3. BLUE\n");
        printf("4. YELLOW\n");
        printf("5. CYAN\n");
        printf("6. MAGENTA\n");
        printf("7. WHITE\n");
        printf("8. CUSTOM RGB\n");
        printf("0. LED OFF\n");
        printf("q. EXIT\n");

        printf("Select: ");

        if (scanf(" %c", &choice) != 1)
            break;

        switch (choice)
        {
            case '1':
                setRGB(100, 0, 0);
                printf("RED\n");
                break;

            case '2':
                setRGB(0, 100, 0);
                printf("GREEN\n");
                break;

            case '3':
                setRGB(0, 0, 100);
                printf("BLUE\n");
                break;

            case '4':
                setRGB(100, 100, 0);
                printf("YELLOW\n");
                break;

            case '5':
                setRGB(0, 100, 100);
                printf("CYAN\n");
                break;

            case '6':
                setRGB(100, 0, 100);
                printf("MAGENTA\n");
                break;

            case '7':
                setRGB(100, 100, 100);
                printf("WHITE\n");
                break;

            case '8':
            {
                int r, g, b;

                printf("R (0~100): ");
                if (scanf("%d", &r) != 1) break;

                printf("G (0~100): ");
                if (scanf("%d", &g) != 1) break;

                printf("B (0~100): ");
                if (scanf("%d", &b) != 1) break;

                if (r < 0 || r > 100 ||
                    g < 0 || g > 100 ||
                    b < 0 || b > 100)
                {
                    printf("Invalid brightness!\n");
                    break;
                }

                setRGB(r, g, b);
                printf("CUSTOM RGB: %d, %d, %d\n", r, g, b);
                break;
            }

            case '0':
                setRGB(0, 0, 0);
                printf("LED OFF\n");
                break;

            case 'q':
            case 'Q':
                setRGB(0, 0, 0);
                printf("Program terminated.\n");
                return 0;

            default:
                printf("Invalid input!\n");
                break;
        }
    }

    setRGB(0, 0, 0);
    return 0;
}

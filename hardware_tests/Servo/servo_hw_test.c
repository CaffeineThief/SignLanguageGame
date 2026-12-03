
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>

#define PWM_CHIP "/sys/class/pwm/pwmchip0"
#define PWM_PATH PWM_CHIP "/pwm2"

#define PERIOD_NS 20000000  // 50Hz = 20ms

int write_value(const char *path, const char *value)
{
    int fd = open(path, O_WRONLY);

    if (fd < 0) {
        perror(path);
        return -1;
    }

    ssize_t len = write(fd, value, strlen(value));

    if (len < 0) {
        perror(path);
        close(fd);
        return -1;
    }

    close(fd);
    return 0;
}

int set_pwm(const char *name, const char *value)
{
    char path[128];

    snprintf(path, sizeof(path), "%s/%s", PWM_PATH, name);
    return write_value(path, value);
}

int main(void)
{
    char period[32];
    char duty[32];

    // PWM 채널 export
    if (access(PWM_PATH, F_OK) != 0) {
        if (write_value(PWM_CHIP "/export", "2") < 0) {
            return 1;
        }

        // sysfs 장치 생성 대기
        for (int i = 0; i < 100; i++) {
            if (access(PWM_PATH, F_OK) == 0)
                break;
            usleep(10000);
        }
    }

    if (access(PWM_PATH, F_OK) != 0) {
        fprintf(stderr, "PWM 채널 생성 실패\n");
        return 1;
    }

    // PWM 비활성화
    if (set_pwm("enable", "0") < 0)
        return 1;

    snprintf(period, sizeof(period), "%d", PERIOD_NS);

    // 주기 설정
    if (set_pwm("period", period) < 0)
        return 1;

    // 초기 위치: 1500us
    snprintf(duty, sizeof(duty), "%d", 1500000);

    if (set_pwm("duty_cycle", duty) < 0)
        return 1;

    // PWM 활성화
    if (set_pwm("enable", "1") < 0)
        return 1;

    printf("SG90 Hardware PWM Test\n");

    int pulse[] = {
        1000000,  // 약 0도
        1500000,  // 약 90도
        2000000,  // 약 180도
        1500000   // 중앙 복귀
    };

    for (int i = 0; i < 4; i++) {
        snprintf(duty, sizeof(duty), "%d", pulse[i]);

        if (set_pwm("duty_cycle", duty) < 0) {
            set_pwm("enable", "0");
            return 1;
        }

        printf("Pulse: %d us\n", pulse[i] / 1000);
        sleep(2);
    }

    // PWM 종료
    set_pwm("enable", "0");

    printf("Servo test finished.\n");

    return 0;
}

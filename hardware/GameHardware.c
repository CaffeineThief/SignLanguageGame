#define _DEFAULT_SOURCE
#include "GameHardware.h"

#include <signal.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <lgpio.h>
#include <softPwm.h>
#include <wiringPi.h>

// Compile with:
// gcc -Wall -Wextra -O2 all_in_one_test_without_cam.c -o all_in_one_test_without_cam -lwiringPi -llgpio

// BCM GPIO numbers
#define BUTTON_COUNT 3
#define BUTTON1_PIN 17
#define BUTTON2_PIN 27
#define BUTTON3_PIN 22

#define RGB_R_PIN 13
#define RGB_B_PIN 6
#define RGB_G_PIN 5

#define DISPLAY_DATA_PIN 25
#define DISPLAY_LATCH_PIN 24
#define DISPLAY_CLOCK_PIN 23
#define DISPLAY_DIGIT1_PIN 26
#define DISPLAY_DIGIT4_PIN 16
#define DISPLAY_DELAY_US 2000
#define DISPLAY_DIGIT_ON 0
#define DISPLAY_DIGIT_OFF 1

#define SERVO_PIN 18
#define SERVO_PWM_CHIP "/sys/class/pwm/pwmchip0"
#define SERVO_PWM_CHANNEL 2
#define SERVO_PWM_PATH SERVO_PWM_CHIP "/pwm2"
#define SERVO_PWM_PERIOD_NS 20000000UL
#define SERVO_LEFT_US 1000
#define SERVO_CENTER_US 1500
#define SERVO_RIGHT_US 2000
#define SERVO_STEP_US 20
#define SERVO_STEP_MS 20

static const int button_pins[BUTTON_COUNT] = {
    BUTTON1_PIN,
    BUTTON2_PIN,
    BUTTON3_PIN
};

static const unsigned char digit_patterns[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66,
    0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

static int gpio_handle = -1;
static int rgb_initialized = 0;
static int servo_pwm_exported_by_us = 0;
static int servo_pwm_active = 0;
static int servo_pulse_us = SERVO_CENTER_US;
static int servo_target_us = SERVO_CENTER_US;
static long long servo_next_step_ms = 0;

static int setup_gpio(void)
{
    gpio_handle = lgGpiochipOpen(4);
    if (gpio_handle < 0) {
        gpio_handle = lgGpiochipOpen(0);
    }
    if (gpio_handle < 0) {
        fprintf(stderr, "lgpio GPIO chip open failed: %s\n",
                lguErrorText(gpio_handle));
        return -1;
    }

    const int output_pins[] = {
        DISPLAY_DATA_PIN,
        DISPLAY_LATCH_PIN,
        DISPLAY_CLOCK_PIN,
        DISPLAY_DIGIT1_PIN,
        DISPLAY_DIGIT4_PIN
    };
    const int initial_values[] = {
        0, 0, 0, DISPLAY_DIGIT_OFF, DISPLAY_DIGIT_OFF
    };

    for (size_t i = 0; i < sizeof(output_pins) / sizeof(output_pins[0]); i++) {
        int result = lgGpioClaimOutput(
            gpio_handle, 0, output_pins[i], initial_values[i]);
        if (result < 0) {
            fprintf(stderr, "BCM GPIO %d setup failed: %s\n",
                    output_pins[i], lguErrorText(result));
            return -1;
        }
    }

    return 0;
}

static int setup_rgb_led(void)
{
    const int pins[] = {RGB_R_PIN, RGB_G_PIN, RGB_B_PIN};
    for (int i = 0; i < 3; i++) {
        if (softPwmCreate(pins[i], 100, 100) < 0) return -1;
        rgb_initialized++;
    }
    return 0;
}

int set_rgb(int red, int green, int blue)
{
    if (red < 0 || red > 100 ||
        green < 0 || green > 100 ||
        blue < 0 || blue > 100) {
        fprintf(stderr, "RGB brightness must be between 0 and 100\n");
        return -1;
    }

    // The RGB LED is common-anode, so invert each PWM value.
    softPwmWrite(RGB_R_PIN, 100 - red);
    softPwmWrite(RGB_G_PIN, 100 - green);
    softPwmWrite(RGB_B_PIN, 100 - blue);
    return 0;
}

static int gpio_write_checked(int pin, int value)
{
    int result = lgGpioWrite(gpio_handle, pin, value);
    if (result < 0) {
        fprintf(stderr, "BCM GPIO %d write failed: %s\n",
                pin, lguErrorText(result));
        return -1;
    }
    return 0;
}

static int shift_out(unsigned char data)
{
    if (gpio_write_checked(DISPLAY_LATCH_PIN, 0) < 0) {
        return -1;
    }

    for (int bit = 7; bit >= 0; bit--) {
        if (gpio_write_checked(DISPLAY_CLOCK_PIN, 0) < 0 ||
            gpio_write_checked(DISPLAY_DATA_PIN, (data >> bit) & 1) < 0 ||
            gpio_write_checked(DISPLAY_CLOCK_PIN, 1) < 0) {
            return -1;
        }
    }

    if (gpio_write_checked(DISPLAY_LATCH_PIN, 1) < 0 ||
        gpio_write_checked(DISPLAY_LATCH_PIN, 0) < 0) {
        return -1;
    }
    return 0;
}

static int display_digit(int digit_pin, int number, int dot)
{
    if (number < 0 || number > 9) {
        fprintf(stderr, "7-segment digit must be between 0 and 9\n");
        return -1;
    }

    if (gpio_write_checked(DISPLAY_DIGIT1_PIN, DISPLAY_DIGIT_OFF) < 0 ||
        gpio_write_checked(DISPLAY_DIGIT4_PIN, DISPLAY_DIGIT_OFF) < 0 ||
        shift_out(digit_patterns[number] | (dot ? 0x80 : 0)) < 0 ||
        gpio_write_checked(digit_pin, DISPLAY_DIGIT_ON) < 0) {
        return -1;
    }

    usleep(DISPLAY_DELAY_US);
    return gpio_write_checked(digit_pin, DISPLAY_DIGIT_OFF);
}

int display_scores(int first, int second, bool visible, long long now_ms)
{
    if (!visible) {
        if (gpio_write_checked(DISPLAY_DIGIT1_PIN, DISPLAY_DIGIT_OFF) < 0 ||
            gpio_write_checked(DISPLAY_DIGIT4_PIN, DISPLAY_DIGIT_OFF) < 0) return -1;
        return 0;
    }
    if (first < 0 || second < 0) return -1;
    int maximum = first > second ? first : second;
    int digits = 1;
    for (int n = maximum; n >= 10; n /= 10) digits++;
    // 두 자리만 배선되어 있어 10점 이상은 상위 자리부터 번갈아 표시한다.
    int position = (int)((now_ms / 700) % digits);
    int divisor = 1;
    for (int i = position + 1; i < digits; i++) divisor *= 10;
    if (display_digit(DISPLAY_DIGIT1_PIN, (first / divisor) % 10, divisor > 1) < 0 ||
        display_digit(DISPLAY_DIGIT4_PIN, (second / divisor) % 10, divisor > 1) < 0) return -1;
    return 0;
}

static int write_value(const char *path, const char *value)
{
    int fd = open(path, O_WRONLY);
    if (fd < 0) {
        perror(path);
        return -1;
    }

    size_t length = strlen(value);
    ssize_t written = write(fd, value, length);
    if (written < 0) {
        perror(path);
        close(fd);
        return -1;
    }
    if ((size_t)written != length) {
        fprintf(stderr, "Incomplete write to %s\n", path);
        close(fd);
        return -1;
    }
    if (close(fd) < 0) {
        perror(path);
        return -1;
    }
    return 0;
}

static int set_servo_pwm_value(const char *attribute, const char *value)
{
    char path[128];
    int length = snprintf(path, sizeof(path), "%s/%s",
                          SERVO_PWM_PATH, attribute);
    if (length < 0 || (size_t)length >= sizeof(path)) {
        fprintf(stderr, "Servo PWM attribute path is too long\n");
        return -1;
    }
    return write_value(path, value);
}

static int setup_servo_pwm(void)
{
    if (access(SERVO_PWM_PATH, F_OK) != 0) {
        char channel[16];
        snprintf(channel, sizeof(channel), "%d", SERVO_PWM_CHANNEL);
        if (write_value(SERVO_PWM_CHIP "/export", channel) < 0) {
            return -1;
        }
        servo_pwm_exported_by_us = 1;

        for (int i = 0; i < 100; i++) {
            if (access(SERVO_PWM_PATH, F_OK) == 0) {
                break;
            }
            usleep(10000);
        }
    }

    if (access(SERVO_PWM_PATH, F_OK) != 0) {
        fprintf(stderr, "Servo hardware PWM channel was not created\n");
        return -1;
    }

    char value[32];
    if (set_servo_pwm_value("enable", "0") < 0) {
        return -1;
    }

    snprintf(value, sizeof(value), "%lu", SERVO_PWM_PERIOD_NS);
    if (set_servo_pwm_value("period", value) < 0) {
        return -1;
    }

    snprintf(value, sizeof(value), "%lu",
             (unsigned long)SERVO_CENTER_US * 1000UL);
    if (set_servo_pwm_value("duty_cycle", value) < 0) {
        return -1;
    }
    servo_pwm_active = 1;
    if (set_servo_pwm_value("enable", "1") < 0) {
        return -1;
    }
    servo_pulse_us = SERVO_CENTER_US;
    servo_target_us = SERVO_CENTER_US;
    servo_next_step_ms = 0;
    printf("Servo HardPWM enabled on BCM GPIO %d (center: %d us)\n",
           SERVO_PIN, SERVO_CENTER_US);
    return 0;
}

static int set_servo(int pulse_width_us)
{
    if (pulse_width_us < SERVO_LEFT_US ||
        pulse_width_us > SERVO_RIGHT_US) {
        fprintf(stderr, "Servo pulse must be between %d and %d us\n",
                SERVO_LEFT_US, SERVO_RIGHT_US);
        return -1;
    }

    char duty_cycle[32];
    snprintf(duty_cycle, sizeof(duty_cycle), "%lu",
             (unsigned long)pulse_width_us * 1000UL);
    if (set_servo_pwm_value("duty_cycle", duty_cycle) < 0) {
        fprintf(stderr, "Failed to set servo HardPWM pulse to %d us\n",
                pulse_width_us);
        return -1;
    }
    return 0;
}

int update_servo(long long now_ms)
{
    if (servo_pulse_us == servo_target_us) return 0;
    if (now_ms < servo_next_step_ms) return 1;

    int step = servo_target_us - servo_pulse_us;
    if (step > SERVO_STEP_US) step = SERVO_STEP_US;
    if (step < -SERVO_STEP_US) step = -SERVO_STEP_US;
    if (set_servo(servo_pulse_us + step) < 0) return -1;
    servo_pulse_us += step;
    servo_next_step_ms = now_ms + SERVO_STEP_MS;
    return servo_pulse_us != servo_target_us;
}

void cleanup_hardware(void)
{
    const int rgb_pins[] = {RGB_R_PIN, RGB_G_PIN, RGB_B_PIN};
    for (int i = 0; i < rgb_initialized; i++) {
        softPwmStop(rgb_pins[i]);
        digitalWrite(rgb_pins[i], HIGH);
    }
    rgb_initialized = 0;

    if (servo_pwm_active) {
        set_servo_pwm_value("enable", "0");
        servo_pwm_active = 0;
    }
    if (servo_pwm_exported_by_us) {
        write_value(SERVO_PWM_CHIP "/unexport", "2");
        servo_pwm_exported_by_us = 0;
    }

    if (gpio_handle >= 0) {
        gpio_write_checked(DISPLAY_DIGIT1_PIN, DISPLAY_DIGIT_OFF);
        gpio_write_checked(DISPLAY_DIGIT4_PIN, DISPLAY_DIGIT_OFF);
        shift_out(0x00);
        lgGpiochipClose(gpio_handle);
        gpio_handle = -1;
    }
}

int setup_hardware(void)
{
    if (wiringPiSetupGpio() == -1) return -1;
    for (int i = 0; i < BUTTON_COUNT; i++) {
        pinMode(button_pins[i], INPUT);
        pullUpDnControl(button_pins[i], PUD_UP);
    }
    if (setup_rgb_led() < 0 || setup_gpio() < 0 || setup_servo_pwm() < 0) {
        cleanup_hardware();
        return -1;
    }
    return 0;
}

int read_button(int index)
{
    if (index < 0 || index >= BUTTON_COUNT) return -1;
    return digitalRead(button_pins[index]);
}

int point_player(int player)
{
    if (player < 0 || player > 1) return -1;
    servo_target_us = player == 0 ? SERVO_LEFT_US : SERVO_RIGHT_US;
    return 0;
}

void center_servo(void)
{
    servo_target_us = SERVO_CENTER_US;
}

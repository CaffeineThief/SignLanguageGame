
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>

int main(void)
{
    printf("카메라 하드웨어 테스트 시작!\n");

    int result = system(
        "rpicam-vid -n -t 3000 "
        "--codec mjpeg -o /tmp/camera_test.mjpeg"
    );

    if (result == -1 || !WIFEXITED(result) ||
        WEXITSTATUS(result) != 0)
    {
        printf("카메라 캡처 실패!\n");
        return 1;
    }

    printf("카메라 비디오 캡처 성공!\n");

    result = system(
        "ffmpeg -y -i /tmp/camera_test.mjpeg "
        "-frames:v 1 camera_test.jpg"
    );

    if (result == -1 || !WIFEXITED(result) ||
        WEXITSTATUS(result) != 0)
    {
        printf("이미지 변환 실패!\n");
        return 1;
    }

    printf("이미지 저장됨: camera_test.jpg\n");

    return 0;
}

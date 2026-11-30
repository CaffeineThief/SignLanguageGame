#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    const int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) { perror("socket"); return 1; }

    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons(45873);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(server, (struct sockaddr*)&address, sizeof(address)) < 0
        || listen(server, 1) < 0) {
        perror("bind/listen");
        close(server);
        return 1;
    }

    puts("Python 연결 대기: 127.0.0.1:45873");
    fflush(stdout);
    const int client = accept(server, NULL, NULL);
    close(server);
    if (client < 0) { perror("accept"); return 1; }

    // TCP 수신 경계와 JSON 메시지 경계가 달라 줄바꿈까지 모은다.
    char message[4097];
    size_t length = 0;
    char ch;
    int status = 0;
    while (1) {
        const ssize_t count = recv(client, &ch, 1, 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            if (count < 0) { perror("recv"); status = 1; }
            if (length != 0) {
                fputs("완성되지 않은 메시지\n", stderr);
                status = 1;
            }
            break;
        }
        if (ch != '\n') {
            if (length >= sizeof(message) - 1) {
                fputs("메시지 크기 초과\n", stderr);
                status = 1;
                break;
            }
            message[length++] = ch;
            continue;
        }

        // TODO: JSON에서 label을 읽어 게임 판정 함수에 전달.
        message[length] = '\0';
        printf("수신 JSON: %s\n", message);
        fflush(stdout);
        length = 0;

        // ok는 수신 확인이며 정답 여부가 아니다.
        const char reply[] = "{\"ok\":true}\n";
        size_t sent = 0;
        while (sent < sizeof(reply) - 1) {
            const ssize_t count = send(client, reply + sent, sizeof(reply) - 1 - sent, 0);
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) {
                perror("send");
                close(client);
                return 1;
            }
            sent += (size_t)count;
        }
    }
    close(client);
    return status;
}

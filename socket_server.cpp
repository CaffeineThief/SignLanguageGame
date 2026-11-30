#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <iostream>
#include <string>

int main() {
    std::signal(SIGPIPE, SIG_IGN);
    const int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) { std::perror("socket"); return 1; }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(45873);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0
        || listen(server, 1) < 0) {
        std::perror("bind/listen");
        close(server);
        return 1;
    }

    std::cout << "Python 연결 대기: 127.0.0.1:45873" << std::endl;
    const int client = accept(server, nullptr, nullptr);
    close(server);
    if (client < 0) { std::perror("accept"); return 1; }

    // TCP 수신 경계와 JSON 메시지 경계가 달라 줄바꿈까지 모은다.
    std::string message;
    char ch;
    int status = 0;
    while (true) {
        const auto count = recv(client, &ch, 1, 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            if (count < 0) { std::perror("recv"); status = 1; }
            if (!message.empty()) {
                std::cerr << "완성되지 않은 메시지\n";
                status = 1;
            }
            break;
        }
        if (ch != '\n') {
            if (message.size() >= 4096) {
                std::cerr << "메시지 크기 초과\n";
                status = 1;
                break;
            }
            message += ch;
            continue;
        }

        // TODO: JSON에서 label을 읽어 게임 판정 함수에 전달.
        std::cout << "수신 JSON: " << message << std::endl;
        message.clear();

        // ok는 수신 확인이며 정답 여부가 아니다.
        const std::string reply = "{\"ok\":true}\n";
        std::size_t sent = 0;
        while (sent < reply.size()) {
            const auto count = send(client, reply.data() + sent, reply.size() - sent, 0);
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) {
                std::perror("send");
                close(client);
                return 1;
            }
            sent += static_cast<std::size_t>(count);
        }
    }
    close(client);
    return status;
}

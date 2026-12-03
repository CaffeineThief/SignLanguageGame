#include "SocketManager.h"

#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

void socket_manager_init(SocketManager *sm, int port) {
    sm->port = port;
    sm->server_fd = -1;
}

bool socket_manager_start_server(SocketManager *sm) {
    if (sm->port < 1 || sm->port > 65535 || sm->server_fd >= 0) return false;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    int enabled = 1;
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons((unsigned short)sm->port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)) < 0
        || bind(fd, (struct sockaddr *)&address, sizeof(address)) < 0
        || listen(fd, 1) < 0) {
        close(fd);
        return false;
    }
    sm->server_fd = fd;
    return true;
}

int socket_manager_accept_client(SocketManager *sm) {
    // 미접속 상태에서도 worker가 종료 요청을 확인한다.
    struct pollfd input = {sm->server_fd, POLLIN, 0};
    if (poll(&input, 1, 100) <= 0 || !(input.revents & POLLIN)) return -1;
    int fd = accept(sm->server_fd, NULL, NULL);
    if (fd < 0) return -1;
#ifdef SO_NOSIGPIPE
    int enabled = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled)) < 0) {
        close(fd);
        return -1;
    }
#endif
    struct timeval timeout = {5, 0};
    if (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

bool socket_manager_recv_line(int fd, char *out, size_t size) {
    if (!out || size < 2) return false;
    size_t length = 0;
    out[0] = '\0';
    for (;;) {
        char ch;
        ssize_t count = recv(fd, &ch, 1, 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0 || ch == '\0') return false;
        if (ch == '\n') {
            out[length] = '\0';
            return true;
        }
        if (length >= size - 1) return false;
        out[length++] = ch;
    }
}

bool socket_manager_send_line(int fd, const char *line) {
    if (!line) return false;
    size_t length = strlen(line), sent = 0;
    if (!length || line[length - 1] != '\n') return false;
    while (sent < length) {
#ifdef MSG_NOSIGNAL
        ssize_t count = send(fd, line + sent, length - sent, MSG_NOSIGNAL);
#else
        ssize_t count = send(fd, line + sent, length - sent, 0);
#endif
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        sent += (size_t)count;
    }
    return true;
}

void socket_manager_close_client(int fd) {
    if (fd >= 0) close(fd);
}

void socket_manager_stop_server(SocketManager *sm) {
    if (sm->server_fd >= 0) close(sm->server_fd);
    sm->server_fd = -1;
}

#ifndef COMMUNICATION_SOCKET_MANAGER_H
#define COMMUNICATION_SOCKET_MANAGER_H

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    int port;
    int server_fd;
} SocketManager;

void socket_manager_init(SocketManager *sm, int port);
bool socket_manager_start_server(SocketManager *sm);
int socket_manager_accept_client(SocketManager *sm);
bool socket_manager_recv_line(int client_fd, char *out_buf, size_t buf_size);
// line은 줄바꿈 하나로 끝나야 한다.
bool socket_manager_send_line(int client_fd, const char *line);
void socket_manager_close_client(int client_fd);
void socket_manager_stop_server(SocketManager *sm);

#endif

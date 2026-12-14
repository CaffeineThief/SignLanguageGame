#define _POSIX_C_SOURCE 200809L
#include "AIClient.h"
#include "SocketManager.h"

#include <json-c/json.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/socket.h>
#include <stdio.h>
#include <time.h>

static SocketManager manager;
static pthread_t worker;
static bool started = false;
static atomic_bool running = false;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static int client_fd = -1;
static AIResult latest_result;
static bool has_result = false;
static long long turn_id = 0, start_ms = 0, deadline_ms = 0, last_contact_ms = 0;
static long long last_hand_detected_ms = 0;
static int player = 0;
static bool active = false;

#define HAND_DETECTION_TIMEOUT_MS 1000

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static bool integer_field(struct json_object *root, const char *name, long long *out) {
    struct json_object *value;
    if (!json_object_object_get_ex(root, name, &value) ||
        !json_object_is_type(value, json_type_int)) return false;
    *out = json_object_get_int64(value);
    return *out >= 0;
}

static bool read_message(const char *line, AIResult *result, bool *poll_request,
                         bool *has_hand_status, bool *hand_detected) {
    struct json_tokener *tok = json_tokener_new();
    if (!tok) return false;
    json_tokener_set_flags(tok, JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
    size_t length = strlen(line);
    struct json_object *root = json_tokener_parse_ex(tok, line, (int)length);
    struct json_object *value = NULL;
    bool ok = json_tokener_get_error(tok) == json_tokener_success &&
        json_tokener_get_parse_end(tok) == length &&
        json_object_is_type(root, json_type_object);
    *poll_request = ok && json_object_object_get_ex(root, "type", &value) &&
        json_object_is_type(value, json_type_string) &&
        json_object_get_string_len(value) == 4 &&
        strcmp(json_object_get_string(value), "poll") == 0;
    *has_hand_status = false;
    *hand_detected = false;
    if (ok && *poll_request &&
        json_object_object_get_ex(root, "hand_detected", &value)) {
        ok = json_object_is_type(value, json_type_boolean);
        if (ok) {
            *has_hand_status = true;
            *hand_detected = json_object_get_boolean(value);
        }
    } else if (ok && !*poll_request) {
        ok = json_object_object_get_ex(root, "label", &value) &&
             json_object_is_type(value, json_type_string);
        if (ok) {
            const char *text = json_object_get_string(value);
            size_t bytes = (size_t)json_object_get_string_len(value);
            ok = bytes > 0 && bytes < sizeof(result->label) && strlen(text) == bytes;
            for (size_t i = 0; ok && i < bytes; i++)
                if ((unsigned char)text[i] < 0x20) ok = false;
            if (ok) memcpy(result->label, text, bytes + 1);
        }
        ok = ok && integer_field(root, "turn_id", &result->turn_id) &&
             integer_field(root, "captured_ms", &result->captured_ms) &&
             integer_field(root, "sequence_start_ms", &result->sequence_start_ms);
    }
    json_object_put(root);
    json_tokener_free(tok);
    return ok;
}

static void *worker_loop(void *arg) {
    (void)arg;
    char line[4097], reply[512];
    while (atomic_load(&running)) {
        int fd = socket_manager_accept_client(&manager);
        if (fd < 0) continue;
        pthread_mutex_lock(&mutex);
        if (!atomic_load(&running)) {
            pthread_mutex_unlock(&mutex);
            socket_manager_close_client(fd);
            break;
        }
        client_fd = fd;
        last_contact_ms = now_ms();
        last_hand_detected_ms = 0;
        has_result = false;
        pthread_mutex_unlock(&mutex);

        while (atomic_load(&running)
               && socket_manager_recv_line(fd, line, sizeof(line))) {
            AIResult result = {0};
            bool poll_request = false;
            bool has_hand_status = false, hand_detected = false;
            bool ok = read_message(line, &result, &poll_request,
                                   &has_hand_status, &hand_detected);
            pthread_mutex_lock(&mutex);
            long long now = now_ms();
            if (ok) last_contact_ms = now;
            if (ok && poll_request && has_hand_status && active && hand_detected)
                last_hand_detected_ms = now;
            if (ok && !poll_request) {
                ok = active && result.turn_id == turn_id && now < deadline_ms &&
                    result.sequence_start_ms >= start_ms &&
                    result.captured_ms >= result.sequence_start_ms &&
                    result.captured_ms < deadline_ms && result.captured_ms <= now;
                if (ok) {
                    latest_result = result;
                    has_result = true;
                }
            }
            snprintf(reply, sizeof(reply),
                     "{\"ok\":%s,\"turn_id\":%lld,\"player\":%d,\"active\":%s,"
                     "\"start_ms\":%lld,\"deadline_ms\":%lld}\n",
                     ok ? "true" : "false", turn_id, player,
                     active && now < deadline_ms ? "true" : "false", start_ms, deadline_ms);
            pthread_mutex_unlock(&mutex);
            if (!socket_manager_send_line(fd, reply)) break;
        }
        pthread_mutex_lock(&mutex);
        client_fd = -1;
        has_result = false;
        socket_manager_close_client(fd);
        pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

bool ai_client_start(int port) {
    if (started) return port == manager.port;
    socket_manager_init(&manager, port);
    if (!socket_manager_start_server(&manager)) return false;
    ai_client_set_turn(0, 0, false, 0, 0);
    atomic_store(&running, true);
    if (pthread_create(&worker, NULL, worker_loop, NULL) != 0) {
        atomic_store(&running, false);
        socket_manager_stop_server(&manager);
        return false;
    }
    started = true;
    return true;
}

void ai_client_stop(void) {
    if (!started) return;
    atomic_store(&running, false);
    pthread_mutex_lock(&mutex);
    // close는 worker만 수행해 fd 재사용과 이중 close를 방지한다.
    if (client_fd >= 0) shutdown(client_fd, SHUT_RDWR);
    pthread_mutex_unlock(&mutex);
    pthread_join(worker, NULL);
    socket_manager_stop_server(&manager);
    ai_client_clear_label();
    started = false;
}

bool ai_client_is_connected(void) {
    pthread_mutex_lock(&mutex);
    bool connected = client_fd >= 0 && now_ms() - last_contact_ms < 2000;
    pthread_mutex_unlock(&mutex);
    return connected;
}

bool ai_client_is_hand_detected(void) {
    pthread_mutex_lock(&mutex);
    long long now = now_ms();
    bool detected = active && client_fd >= 0 && last_hand_detected_ms > 0 &&
        now - last_hand_detected_ms < HAND_DETECTION_TIMEOUT_MS;
    pthread_mutex_unlock(&mutex);
    return detected;
}

bool ai_client_pop_result(AIResult *out) {
    if (!out) return false;
    pthread_mutex_lock(&mutex);
    bool ok = has_result;
    if (ok) {
        *out = latest_result;
        has_result = false;
    }
    pthread_mutex_unlock(&mutex);
    return ok;
}

void ai_client_set_turn(long long id, int current_player, bool enabled,
                        long long start, long long deadline) {
    pthread_mutex_lock(&mutex);
    turn_id = id;
    player = current_player;
    active = enabled;
    start_ms = start;
    deadline_ms = deadline;
    last_hand_detected_ms = 0;
    has_result = false;
    pthread_mutex_unlock(&mutex);
}

void ai_client_clear_label(void) {
    pthread_mutex_lock(&mutex);
    has_result = false;
    pthread_mutex_unlock(&mutex);
}

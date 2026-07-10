#define _DARWIN_C_SOURCE
#include "catelog/unisoc_iot_catalog.h"
#include "unisoc_usb.h"

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

enum { COMMAND_CAPACITY = 4096, RESPONSE_LINE_CAPACITY = 128 };
static volatile sig_atomic_t exiting = 0;
static struct termios saved_terminal;
static bool terminal_raw = false;

typedef struct {
    UnisocUsbContext usb;
    libusb_device_handle *device;
    UnisocUsbPort port;
    pthread_t reader;
    bool reader_running;
    atomic_bool connected;
    pthread_mutex_t screen;
    unsigned char command[COMMAND_CAPACITY];
    size_t command_length;
    bool prompt_pending;
    unsigned char response_line[RESPONSE_LINE_CAPACITY];
    size_t response_line_length;
    bool response_final_pending;
} App;

static void stop(int ignored) { (void)ignored; exiting = 1; }
static void restore_terminal(void) { if (terminal_raw) (void)tcsetattr(STDIN_FILENO, TCSANOW, &saved_terminal); }
static bool write_all(int fd, const void *data, size_t length) {
    const unsigned char *p = data;
    while (length) {
        ssize_t n = write(fd, p, length);
        if (n > 0) { p += n; length -= (size_t)n; continue; }
        if (n < 0 && errno == EINTR) continue;
        return false;
    }
    return true;
}
static void print_locked(App *app, const char *text) {
    pthread_mutex_lock(&app->screen); (void)write_all(STDOUT_FILENO, text, strlen(text)); pthread_mutex_unlock(&app->screen);
}
static void redraw_command(const App *app) {
    (void)write_all(STDOUT_FILENO, "\r\x1b[2K> ", 7);
    (void)write_all(STDOUT_FILENO, app->command, app->command_length);
}
static bool is_final_at_result(const unsigned char *line, size_t length) {
    return (length == 2 && !memcmp(line, "OK", 2)) ||
           (length == 5 && !memcmp(line, "ERROR", 5)) ||
           (length == 7 && !memcmp(line, "CONNECT", 7)) ||
           (length == 10 && !memcmp(line, "NO CARRIER", 10)) ||
           (length == 4 && !memcmp(line, "BUSY", 4)) ||
           (length == 9 && !memcmp(line, "NO ANSWER", 9)) ||
           (length == 11 && !memcmp(line, "NO DIALTONE", 11)) ||
           (length >= 11 && !memcmp(line, "+CME ERROR:", 11)) ||
           (length >= 11 && !memcmp(line, "+CMS ERROR:", 11));
}
static bool received_final_at_result(App *app, unsigned char byte) {
    if (byte == '\r') {
        app->response_final_pending = is_final_at_result(app->response_line, app->response_line_length);
        app->response_line_length = 0;
        return false;
    }
    if (byte == '\n') {
        bool result = app->response_final_pending || is_final_at_result(app->response_line, app->response_line_length);
        app->response_final_pending = false;
        app->response_line_length = 0;
        return result;
    }
    app->response_final_pending = false;
    if (app->response_line_length < sizeof(app->response_line)) app->response_line[app->response_line_length++] = byte;
    return false;
}
static int raw_terminal(void) {
    if (tcgetattr(STDIN_FILENO, &saved_terminal)) return -1;
    struct termios raw = saved_terminal; cfmakeraw(&raw); raw.c_cc[VMIN] = 0; raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw)) return -1;
    terminal_raw = true; return 0;
}
static int parse_interface(const char *text) {
    if (strncmp(text, "MI_", 3) == 0) text += 3;
    char *end = NULL; long value = strtol(text, &end, 16);
    return end != text && *end == '\0' && value >= 0 && value <= 255 ? (int)value : -2;
}
static void print_device(UnisocDeviceId device) { printf("%04X:%04X", device.vendor_id, device.product_id); }
static void list_candidates(App *app) {
    UnisocDeviceId ids[32];
    size_t count = unisoc_usb_list_connected(&app->usb, kUnisocIotCatalog, kUnisocIotCatalogCount, ids, 32);
    if (!count) { puts("No supported UNISOC IOT device is connected."); return; }
    puts("Connected supported devices:");
    for (size_t i = 0; i < count; ++i) {
        printf("  "); print_device(ids[i]); printf(":");
        for (size_t p = 0; p < kUnisocIotCatalogCount; ++p)
            if (kUnisocIotCatalog[p].vendor_id == ids[i].vendor_id && kUnisocIotCatalog[p].product_id == ids[i].product_id)
                printf(" %sMI_%02X %s", kUnisocIotCatalog[p].interface_number < 0 ? "" : "",
                       kUnisocIotCatalog[p].interface_number < 0 ? 0 : kUnisocIotCatalog[p].interface_number,
                       kUnisocIotCatalog[p].label);
        putchar('\n');
    }
}
static const UnisocCatalogPort *select_port(UnisocDeviceId id, int requested_interface, bool *ambiguous) {
    const UnisocCatalogPort *selected = NULL; *ambiguous = false;
    for (size_t i = 0; i < kUnisocIotCatalogCount; ++i) {
        const UnisocCatalogPort *port = &kUnisocIotCatalog[i];
        if (port->vendor_id != id.vendor_id || port->product_id != id.product_id) continue;
        if (requested_interface >= 0 && port->interface_number == requested_interface) return port;
        if (requested_interface < 0 && port->is_at) {
            if (selected != NULL) *ambiguous = true;
            else selected = port;
        }
    }
    return selected;
}
static void show_received(App *app, const unsigned char *data, size_t length) {
    pthread_mutex_lock(&app->screen);
    if (app->command_length) (void)write_all(STDOUT_FILENO, "\r\x1b[2K", 5);
    if (app->prompt_pending) {
        for (size_t i = 0; i < length; ++i) {
            (void)write_all(STDOUT_FILENO, data + i, 1);
            if (received_final_at_result(app, data[i])) {
                app->prompt_pending = false;
                if (!app->command_length) (void)write_all(STDOUT_FILENO, "> ", 2);
            }
        }
    } else (void)write_all(STDOUT_FILENO, data, length);
    if (app->command_length) {
        if (!length || (data[length - 1] != '\r' && data[length - 1] != '\n')) (void)write_all(STDOUT_FILENO, "\r\n", 2);
        redraw_command(app);
    }
    pthread_mutex_unlock(&app->screen);
}
static void *read_usb(void *argument) {
    App *app = argument; unsigned char buffer[16384];
    while (atomic_load(&app->connected) && !exiting) {
        int transferred = 0;
        int result = unisoc_usb_port_read(&app->port, buffer, sizeof(buffer), &transferred, 1000);
        if (result == LIBUSB_SUCCESS && transferred) show_received(app, buffer, (size_t)transferred);
        else if (result != LIBUSB_SUCCESS && result != LIBUSB_ERROR_TIMEOUT) {
            fprintf(stderr, "\nUSB read failed: %s\n", unisoc_usb_error_name(result)); atomic_store(&app->connected, false);
        }
    }
    return NULL;
}
static void disconnect_device(App *app) {
    atomic_store(&app->connected, false);
    if (app->reader_running) { (void)pthread_join(app->reader, NULL); app->reader_running = false; }
    unisoc_usb_release_port(&app->port);
    if (app->device) { libusb_close(app->device); app->device = NULL; }
}
static bool connect_device(App *app, UnisocDeviceId id, int requested_interface) {
    bool ambiguous = false; const UnisocCatalogPort *record = select_port(id, requested_interface, &ambiguous);
    if (!record || (requested_interface < 0 && ambiguous)) {
        if (ambiguous) fprintf(stderr, "Multiple AT interfaces are available for %04X:%04X. Use --interface MI_XX.\n", id.vendor_id, id.product_id);
        else fprintf(stderr, "No automatic AT interface is available for %04X:%04X. Use --interface MI_XX.\n", id.vendor_id, id.product_id);
        return false;
    }
    if (record->interface_number < 0) { fprintf(stderr, "This device-wide record requires --interface MI_XX.\n"); return false; }
    app->device = unisoc_usb_open_device(&app->usb, id);
    if (!app->device) return false;
    int result = unisoc_usb_claim_port(app->device, record->interface_number, &app->port);
    if (result != LIBUSB_SUCCESS) {
        fprintf(stderr, "Cannot claim MI_%02X: %s. Stop unisoc-serial-bridge first.\n", record->interface_number, unisoc_usb_error_name(result));
        disconnect_device(app); return false;
    }
    atomic_store(&app->connected, true);
    app->command_length = 0;
    app->prompt_pending = false;
    app->response_line_length = 0;
    app->response_final_pending = false;
    if (pthread_create(&app->reader, NULL, read_usb, app)) { perror("Cannot create USB reader"); disconnect_device(app); return false; }
    app->reader_running = true;
    char status[256];
    snprintf(status, sizeof(status), "\r\nConnected to %04X:%04X MI_%02X (%s).\r\nType an AT command and press Enter to send. Ctrl-C exits.\r\n> ",
             id.vendor_id, id.product_id, record->interface_number, record->label);
    print_locked(app, status); return true;
}
int main(int argc, char **argv) {
    UnisocDeviceId requested_device = {0}; bool has_device = false, list_only = false; int requested_interface = -1;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--list")) list_only = true;
        else if (!strcmp(argv[i], "--device") && i + 1 < argc) has_device = unisoc_usb_parse_device_id(argv[++i], &requested_device);
        else if (!strcmp(argv[i], "--interface") && i + 1 < argc) requested_interface = parse_interface(argv[++i]);
        else { fprintf(stderr, "Usage: %s [--list] [--device VID:PID] [--interface MI_XX]\n", argv[0]); return 1; }
    }
    if (requested_interface == -2 || (argc > 1 && !list_only && !has_device && strstr(argv[argc - 1], "--device"))) {
        fprintf(stderr, "Invalid selector.\n"); return 1;
    }
    App app = {.connected = ATOMIC_VAR_INIT(false), .screen = PTHREAD_MUTEX_INITIALIZER};
    int result = unisoc_usb_context_init(&app.usb);
    if (result != LIBUSB_SUCCESS) { fprintf(stderr, "Cannot initialize libusb: %s\n", unisoc_usb_error_name(result)); return 1; }
    if (list_only) { list_candidates(&app); unisoc_usb_context_destroy(&app.usb); return 0; }
    if (raw_terminal()) { perror("Cannot configure terminal"); unisoc_usb_context_destroy(&app.usb); return 1; }
    atexit(restore_terminal); signal(SIGINT, stop); signal(SIGTERM, stop);
    bool waiting = false;
    while (!exiting) {
        if (!atomic_load(&app.connected)) {
            disconnect_device(&app);
            UnisocDeviceId candidates[32];
            size_t count = unisoc_usb_list_connected(&app.usb, kUnisocIotCatalog, kUnisocIotCatalogCount, candidates, 32);
            UnisocDeviceId selected = {0};
            if (has_device) selected = requested_device;
            else if (count == 1) selected = candidates[0];
            else if (count > 1) { fprintf(stderr, "Multiple supported devices are connected. Use --device VID:PID.\n"); break; }
            else {
                if (!waiting) { print_locked(&app, "\r\nWaiting for a supported UNISOC IOT device...\r\n"); waiting = true; }
                sleep(1); continue;
            }
            if (!connect_device(&app, selected, requested_interface)) { sleep(1); continue; }
            waiting = false;
        }
        fd_set readable; FD_ZERO(&readable); FD_SET(STDIN_FILENO, &readable);
        struct timeval timeout = {.tv_sec = 0, .tv_usec = 200000};
        int ready = select(STDIN_FILENO + 1, &readable, NULL, NULL, &timeout);
        if (ready <= 0) continue;
        unsigned char input[256]; ssize_t count = read(STDIN_FILENO, input, sizeof(input));
        for (ssize_t i = 0; i < count && !exiting; ++i) {
            unsigned char key = input[i];
            if (key == 3 || key == 4) { exiting = 1; break; }
            pthread_mutex_lock(&app.screen);
            if (key == '\r' || key == '\n') {
                size_t length = app.command_length; app.command_length = 0; app.prompt_pending = true; app.response_line_length = 0; app.response_final_pending = false;
                pthread_mutex_unlock(&app.screen);
                unsigned char frame[COMMAND_CAPACITY + 2]; memcpy(frame, app.command, length); frame[length] = '\r'; frame[length + 1] = '\n';
                result = unisoc_usb_port_write(&app.port, frame, length + 2, 1000);
                if (result != LIBUSB_SUCCESS) { fprintf(stderr, "\nUSB write failed: %s\n", unisoc_usb_error_name(result)); atomic_store(&app.connected, false); }
                continue;
            }
            if ((key == 8 || key == 127) && app.command_length) { --app.command_length; redraw_command(&app); }
            else if (key >= 32 && app.command_length < sizeof(app.command)) {
                app.command[app.command_length++] = key; (void)write_all(STDOUT_FILENO, &key, 1);
            }
            pthread_mutex_unlock(&app.screen);
        }
    }
    disconnect_device(&app); unisoc_usb_context_destroy(&app.usb); print_locked(&app, "\r\nAT terminal exited.\r\n"); pthread_mutex_destroy(&app.screen); return 0;
}

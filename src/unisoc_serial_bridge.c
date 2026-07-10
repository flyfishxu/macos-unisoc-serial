#define _DARWIN_C_SOURCE
#include "catelog/unisoc_iot_catalog.h"
#include "unisoc_usb.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

enum { MAX_PORTS = 64, BUFFER_SIZE = 16384 };
static volatile sig_atomic_t interrupted = 0;
static void stop(int ignored) { (void)ignored; interrupted = 1; }

typedef struct Bridge Bridge;
typedef struct {
    Bridge *bridge;
    UnisocUsbPort usb;
    const char *label;
    int master, slave;
    char path[1024];
    char legacy_path[1024];
    pthread_t reader, writer;
    bool started;
} Channel;
struct Bridge {
    UnisocUsbContext usb;
    libusb_device_handle *device;
    UnisocDeviceId selected;
    const char *root;
    atomic_bool stopping;
    Channel channels[MAX_PORTS];
    size_t count;
};

static bool write_all(int fd, const void *data, size_t length) {
    const unsigned char *p = data;
    while (length) { ssize_t n = write(fd, p, length); if (n > 0) { p += n; length -= (size_t)n; } else if (n < 0 && errno == EINTR) continue; else return false; }
    return true;
}
static void slug(const char *label, char *out, size_t capacity) {
    size_t n = 0; bool dash = false;
    for (; *label && n + 1 < capacity; ++label) {
        unsigned char c = (unsigned char)*label;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { out[n++] = (char)((c >= 'A' && c <= 'Z') ? c + 32 : c); dash = false; }
        else if (!dash && n) { out[n++] = '-'; dash = true; }
    }
    if (n && out[n - 1] == '-') --n; out[n] = '\0';
}
static int create_pty(Channel *channel, const char *directory) {
    channel->master = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (channel->master < 0 || grantpt(channel->master) || unlockpt(channel->master)) return -1;
    char slave_name[128];
    if (ptsname_r(channel->master, slave_name, sizeof(slave_name))) return -1;
    channel->slave = open(slave_name, O_RDWR | O_NOCTTY);
    if (channel->slave < 0) return -1;
    struct termios raw; if (!tcgetattr(channel->slave, &raw)) { cfmakeraw(&raw); (void)tcsetattr(channel->slave, TCSANOW, &raw); }
    char name[160]; slug(channel->label, name, sizeof(name));
    snprintf(channel->path, sizeof(channel->path), "%s/%s-MI_%02X", directory, name, channel->usb.interface_number);
    (void)unlink(channel->path);
    return symlink(slave_name, channel->path);
}
static void destroy_channel(Channel *channel) {
    if (channel->path[0]) (void)unlink(channel->path);
    if (channel->legacy_path[0]) (void)unlink(channel->legacy_path);
    if (channel->slave >= 0) close(channel->slave);
    if (channel->master >= 0) close(channel->master);
    unisoc_usb_release_port(&channel->usb);
    memset(channel, 0, sizeof(*channel)); channel->master = channel->slave = -1;
}
static void *read_usb(void *argument) {
    Channel *channel = argument; unsigned char buffer[BUFFER_SIZE];
    while (!atomic_load(&channel->bridge->stopping) && !interrupted) {
        int transferred = 0;
        int result = unisoc_usb_port_read(&channel->usb, buffer, sizeof(buffer), &transferred, 1000);
        if (result == LIBUSB_SUCCESS && transferred) (void)write_all(channel->master, buffer, (size_t)transferred);
        else if (result != LIBUSB_SUCCESS && result != LIBUSB_ERROR_TIMEOUT) { fprintf(stderr, "%s read failed: %s\n", channel->label, unisoc_usb_error_name(result)); atomic_store(&channel->bridge->stopping, true); }
    }
    return NULL;
}
static void *write_usb(void *argument) {
    Channel *channel = argument; unsigned char buffer[BUFFER_SIZE];
    while (!atomic_load(&channel->bridge->stopping) && !interrupted) {
        fd_set read_set; FD_ZERO(&read_set); FD_SET(channel->master, &read_set);
        struct timeval timeout = {.tv_sec = 0, .tv_usec = 200000};
        int ready = select(channel->master + 1, &read_set, NULL, NULL, &timeout);
        if (ready <= 0) continue;
        ssize_t count = read(channel->master, buffer, sizeof(buffer));
        if (count <= 0) continue;
        int result = unisoc_usb_port_write(&channel->usb, buffer, (size_t)count, 1000);
        if (result != LIBUSB_SUCCESS) { fprintf(stderr, "%s write failed: %s\n", channel->label, unisoc_usb_error_name(result)); atomic_store(&channel->bridge->stopping, true); }
    }
    return NULL;
}
static bool add_channel(Bridge *bridge, int interface_number, const char *label, const char *directory) {
    if (bridge->count == MAX_PORTS) return false;
    Channel *channel = &bridge->channels[bridge->count]; memset(channel, 0, sizeof(*channel)); channel->bridge = bridge; channel->label = label; channel->master = channel->slave = -1;
    int result = unisoc_usb_claim_port(bridge->device, interface_number, &channel->usb);
    if (result != LIBUSB_SUCCESS) { fprintf(stderr, "Skipping MI_%02X (%s): %s\n", interface_number, label, unisoc_usb_error_name(result)); return false; }
    if (create_pty(channel, directory)) { perror("Cannot create PTY"); destroy_channel(channel); return false; }
    if (bridge->selected.vendor_id == 0x1782 && bridge->selected.product_id == 0x4d22) {
        const char *legacy = interface_number == 0 ? "AT" : interface_number == 1 ? "DIAG" :
                             interface_number == 2 ? "CM4LOG" : interface_number == 3 ? "LOG" : NULL;
        if (legacy != NULL) {
            snprintf(channel->legacy_path, sizeof(channel->legacy_path), "%s/%s", bridge->root, legacy);
            (void)unlink(channel->legacy_path);
            (void)symlink(channel->path, channel->legacy_path);
        }
    }
    if (pthread_create(&channel->reader, NULL, read_usb, channel) || pthread_create(&channel->writer, NULL, write_usb, channel)) { perror("Cannot create worker"); destroy_channel(channel); return false; }
    channel->started = true; ++bridge->count;
    printf("%s -> %s (IN 0x%02X, OUT 0x%02X)\n", label, channel->path, channel->usb.bulk_in, channel->usb.bulk_out);
    return true;
}
static void cleanup(Bridge *bridge) {
    atomic_store(&bridge->stopping, true);
    for (size_t i = 0; i < bridge->count; ++i) if (bridge->channels[i].started) { pthread_join(bridge->channels[i].reader, NULL); pthread_join(bridge->channels[i].writer, NULL); }
    for (size_t i = 0; i < bridge->count; ++i) destroy_channel(&bridge->channels[i]);
    bridge->count = 0;
    if (bridge->device) { libusb_close(bridge->device); bridge->device = NULL; }
}
static void list_devices(Bridge *bridge) {
    UnisocDeviceId ids[32]; size_t count = unisoc_usb_list_connected(&bridge->usb, kUnisocIotCatalog, kUnisocIotCatalogCount, ids, 32);
    if (!count) puts("No supported UNISOC IOT device is connected.");
    for (size_t i = 0; i < count; ++i) printf("%04X:%04X\n", ids[i].vendor_id, ids[i].product_id);
}
int main(int argc, char **argv) {
    UnisocDeviceId requested = {0}; bool has_requested = false, list_only = false;
    const char *home = getenv("HOME"); char default_root[1024];
    if (!home || snprintf(default_root, sizeof(default_root), "%s/.unisoc-serial", home) >= (int)sizeof(default_root)) return 1;
    const char *root = default_root;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--list")) list_only = true;
        else if (!strcmp(argv[i], "--device") && i + 1 < argc) { if (!(has_requested = unisoc_usb_parse_device_id(argv[++i], &requested))) return 1; }
        else if (!strcmp(argv[i], "--port-dir") && i + 1 < argc) root = argv[++i];
        else { fprintf(stderr, "Usage: %s [--list] [--device VID:PID] [--port-dir DIRECTORY]\n", argv[0]); return 1; }
    }
    if (mkdir(root, 0700) && errno != EEXIST) { perror("Cannot create port directory"); return 1; }
    signal(SIGINT, stop); signal(SIGTERM, stop);
    Bridge bridge = {.root = root, .stopping = ATOMIC_VAR_INIT(false)};
    if (unisoc_usb_context_init(&bridge.usb) != LIBUSB_SUCCESS) return 1;
    if (list_only) { list_devices(&bridge); unisoc_usb_context_destroy(&bridge.usb); return 0; }
    printf("Waiting for a supported UNISOC IOT device...\n");
    while (!interrupted) {
        UnisocDeviceId candidates[32]; size_t found = unisoc_usb_list_connected(&bridge.usb, kUnisocIotCatalog, kUnisocIotCatalogCount, candidates, 32);
        if (!has_requested && found > 1) { fprintf(stderr, "Multiple supported devices are connected. Use --device VID:PID.\n"); break; }
        UnisocDeviceId selected = has_requested ? requested : (found == 1 ? candidates[0] : (UnisocDeviceId){0});
        if (!selected.vendor_id || !(bridge.device = unisoc_usb_open_device(&bridge.usb, selected))) { sleep(1); continue; }
        bridge.selected = selected; atomic_store(&bridge.stopping, false);
        char directory[1024]; snprintf(directory, sizeof(directory), "%s/%04X_%04X", root, selected.vendor_id, selected.product_id);
        if (mkdir(directory, 0700) && errno != EEXIST) { perror("Cannot create device port directory"); cleanup(&bridge); break; }
        for (size_t i = 0; i < kUnisocIotCatalogCount; ++i) {
            const UnisocCatalogPort *record = &kUnisocIotCatalog[i];
            if (record->vendor_id != selected.vendor_id || record->product_id != selected.product_id) continue;
            if (record->interface_number >= 0) (void)add_channel(&bridge, record->interface_number, record->label, directory);
            else { int interfaces[32]; int count = unisoc_usb_list_bulk_interfaces(bridge.device, interfaces, 32); for (int j = 0; j < count; ++j) (void)add_channel(&bridge, interfaces[j], record->label, directory); }
        }
        if (!bridge.count) { fprintf(stderr, "No catalog interface exposes a Bulk IN/OUT pair.\n"); cleanup(&bridge); sleep(1); continue; }
        while (!atomic_load(&bridge.stopping) && !interrupted) usleep(100000);
        cleanup(&bridge);
    }
    unisoc_usb_context_destroy(&bridge.usb); return 0;
}

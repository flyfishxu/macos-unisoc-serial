#ifndef UNISOC_USB_H
#define UNISOC_USB_H

#include <libusb.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint16_t vendor_id;
    uint16_t product_id;
    int interface_number;
    const char *label;
    bool is_at;
} UnisocCatalogPort;

typedef struct {
    uint16_t vendor_id;
    uint16_t product_id;
} UnisocDeviceId;

typedef struct { libusb_context *context; } UnisocUsbContext;

typedef struct {
    libusb_device_handle *device;
    int interface_number;
    uint8_t bulk_in;
    uint8_t bulk_out;
    uint16_t bulk_out_max_packet;
    bool claimed;
} UnisocUsbPort;

int unisoc_usb_context_init(UnisocUsbContext *context);
void unisoc_usb_context_destroy(UnisocUsbContext *context);
size_t unisoc_usb_list_connected(UnisocUsbContext *context, const UnisocCatalogPort *catalog, size_t catalog_count,
                                 UnisocDeviceId *devices, size_t capacity);
bool unisoc_usb_parse_device_id(const char *value, UnisocDeviceId *device);
bool unisoc_usb_device_equal(UnisocDeviceId left, UnisocDeviceId right);
libusb_device_handle *unisoc_usb_open_device(UnisocUsbContext *context, UnisocDeviceId device);
int unisoc_usb_list_bulk_interfaces(libusb_device_handle *device, int *interfaces, size_t capacity);
int unisoc_usb_claim_port(libusb_device_handle *device, int interface_number, UnisocUsbPort *port);
void unisoc_usb_release_port(UnisocUsbPort *port);
int unisoc_usb_port_read(UnisocUsbPort *port, unsigned char *buffer, int length, int *transferred, unsigned timeout_ms);
int unisoc_usb_port_write(UnisocUsbPort *port, const unsigned char *buffer, size_t length, unsigned timeout_ms);
const char *unisoc_usb_error_name(int result);

#endif

#include "unisoc_usb.h"

#include <stdio.h>
#include <string.h>

static bool catalog_has_device(const UnisocCatalogPort *catalog, size_t count, uint16_t vendor, uint16_t product) {
    for (size_t i = 0; i < count; ++i) {
        if (catalog[i].vendor_id == vendor && catalog[i].product_id == product) return true;
    }
    return false;
}

int unisoc_usb_context_init(UnisocUsbContext *context) {
    context->context = NULL;
    return libusb_init(&context->context);
}

void unisoc_usb_context_destroy(UnisocUsbContext *context) {
    if (context->context != NULL) libusb_exit(context->context);
    context->context = NULL;
}

size_t unisoc_usb_list_connected(UnisocUsbContext *context, const UnisocCatalogPort *catalog, size_t catalog_count,
                                 UnisocDeviceId *devices, size_t capacity) {
    libusb_device **list = NULL;
    ssize_t listed = libusb_get_device_list(context->context, &list);
    if (listed < 0) return 0;
    size_t found = 0;
    for (ssize_t i = 0; i < listed; ++i) {
        struct libusb_device_descriptor descriptor;
        if (libusb_get_device_descriptor(list[i], &descriptor) != LIBUSB_SUCCESS ||
            !catalog_has_device(catalog, catalog_count, descriptor.idVendor, descriptor.idProduct)) continue;
        UnisocDeviceId device = {descriptor.idVendor, descriptor.idProduct};
        bool duplicate = false;
        for (size_t j = 0; j < found; ++j) duplicate |= unisoc_usb_device_equal(devices[j], device);
        if (!duplicate && found < capacity) devices[found++] = device;
    }
    libusb_free_device_list(list, 1);
    return found;
}

bool unisoc_usb_parse_device_id(const char *value, UnisocDeviceId *device) {
    unsigned vendor = 0, product = 0;
    char tail = '\0';
    if (sscanf(value, "%x:%x%c", &vendor, &product, &tail) != 2 || vendor > 0xffff || product > 0xffff) return false;
    device->vendor_id = (uint16_t)vendor;
    device->product_id = (uint16_t)product;
    return true;
}

bool unisoc_usb_device_equal(UnisocDeviceId left, UnisocDeviceId right) {
    return left.vendor_id == right.vendor_id && left.product_id == right.product_id;
}

libusb_device_handle *unisoc_usb_open_device(UnisocUsbContext *context, UnisocDeviceId device) {
    return libusb_open_device_with_vid_pid(context->context, device.vendor_id, device.product_id);
}

static bool find_endpoints(libusb_device_handle *device, int interface_number, uint8_t *bulk_in, uint8_t *bulk_out,
                           uint16_t *out_packet_size) {
    struct libusb_config_descriptor *config = NULL;
    if (libusb_get_active_config_descriptor(libusb_get_device(device), &config) != LIBUSB_SUCCESS) return false;
    bool found = false;
    for (int i = 0; i < config->bNumInterfaces && !found; ++i) {
        const struct libusb_interface *interface = &config->interface[i];
        for (int alt = 0; alt < interface->num_altsetting && !found; ++alt) {
            const struct libusb_interface_descriptor *descriptor = &interface->altsetting[alt];
            if (descriptor->bInterfaceNumber != interface_number) continue;
            *bulk_in = 0; *bulk_out = 0; *out_packet_size = 0;
            for (uint8_t ep_index = 0; ep_index < descriptor->bNumEndpoints; ++ep_index) {
                const struct libusb_endpoint_descriptor *ep = &descriptor->endpoint[ep_index];
                if ((ep->bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) != LIBUSB_TRANSFER_TYPE_BULK) continue;
                if ((ep->bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_IN) *bulk_in = ep->bEndpointAddress;
                else { *bulk_out = ep->bEndpointAddress; *out_packet_size = ep->wMaxPacketSize; }
            }
            found = *bulk_in != 0 && *bulk_out != 0;
        }
    }
    libusb_free_config_descriptor(config);
    return found;
}

int unisoc_usb_list_bulk_interfaces(libusb_device_handle *device, int *interfaces, size_t capacity) {
    struct libusb_config_descriptor *config = NULL;
    if (libusb_get_active_config_descriptor(libusb_get_device(device), &config) != LIBUSB_SUCCESS) return 0;
    int count = 0;
    for (int i = 0; i < config->bNumInterfaces; ++i) {
        const struct libusb_interface *interface = &config->interface[i];
        for (int alt = 0; alt < interface->num_altsetting; ++alt) {
            int number = interface->altsetting[alt].bInterfaceNumber;
            uint8_t in = 0, out = 0; uint16_t packet = 0;
            if (!find_endpoints(device, number, &in, &out, &packet)) continue;
            bool duplicate = false;
            for (int seen = 0; seen < count; ++seen) duplicate |= interfaces[seen] == number;
            if (!duplicate && (size_t)count < capacity) interfaces[count++] = number;
        }
    }
    libusb_free_config_descriptor(config);
    return count;
}

int unisoc_usb_claim_port(libusb_device_handle *device, int interface_number, UnisocUsbPort *port) {
    memset(port, 0, sizeof(*port));
    port->interface_number = interface_number;
    if (!find_endpoints(device, interface_number, &port->bulk_in, &port->bulk_out, &port->bulk_out_max_packet))
        return LIBUSB_ERROR_NOT_FOUND;
    int result = libusb_claim_interface(device, interface_number);
    if (result != LIBUSB_SUCCESS) return result;
    port->device = device;
    port->claimed = true;
    uint8_t coding[] = {0x00, 0xc2, 0x01, 0x00, 0x00, 0x00, 0x08};
    result = libusb_control_transfer(device, LIBUSB_ENDPOINT_OUT | LIBUSB_REQUEST_TYPE_CLASS | LIBUSB_RECIPIENT_INTERFACE,
                                     0x20, 0, (uint16_t)interface_number, coding, sizeof(coding), 1000);
    if (result < 0 && result != LIBUSB_ERROR_PIPE)
        fprintf(stderr, "Optional line-coding request on MI_%02X failed: %s\n", interface_number, libusb_error_name(result));
    result = libusb_control_transfer(device, LIBUSB_ENDPOINT_OUT | LIBUSB_REQUEST_TYPE_CLASS | LIBUSB_RECIPIENT_INTERFACE,
                                     0x22, 1, (uint16_t)interface_number, NULL, 0, 1000);
    if (result < 0 && result != LIBUSB_ERROR_PIPE)
        fprintf(stderr, "Optional DTR request on MI_%02X failed: %s\n", interface_number, libusb_error_name(result));
    return LIBUSB_SUCCESS;
}

void unisoc_usb_release_port(UnisocUsbPort *port) {
    if (port->claimed) (void)libusb_release_interface(port->device, port->interface_number);
    memset(port, 0, sizeof(*port));
}

int unisoc_usb_port_read(UnisocUsbPort *port, unsigned char *buffer, int length, int *transferred, unsigned timeout) {
    return libusb_bulk_transfer(port->device, port->bulk_in, buffer, length, transferred, timeout);
}

int unisoc_usb_port_write(UnisocUsbPort *port, const unsigned char *buffer, size_t length, unsigned timeout) {
    size_t offset = 0;
    while (offset < length) {
        int transferred = 0;
        int result = libusb_bulk_transfer(port->device, port->bulk_out, (unsigned char *)buffer + offset,
                                          (int)(length - offset), &transferred, timeout);
        if (result == LIBUSB_ERROR_TIMEOUT) continue;
        if (result != LIBUSB_SUCCESS || transferred <= 0) return result == LIBUSB_SUCCESS ? LIBUSB_ERROR_IO : result;
        offset += (size_t)transferred;
    }
    if (length && port->bulk_out_max_packet && length % port->bulk_out_max_packet == 0) {
        int transferred = 0;
        return libusb_bulk_transfer(port->device, port->bulk_out, NULL, 0, &transferred, timeout);
    }
    return LIBUSB_SUCCESS;
}

const char *unisoc_usb_error_name(int result) { return libusb_error_name(result); }

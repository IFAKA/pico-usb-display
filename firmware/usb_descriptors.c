// Minimal CDC-ACM device (shows up as /dev/cu.usbmodem* on macOS).
#include "tusb.h"
#include "pico/unique_id.h"

static const tusb_desc_device_t desc_device = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE, .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC, .bDeviceSubClass = MISC_SUBCLASS_COMMON, .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x2E8A, .idProduct = 0x000A, .bcdDevice = 0x0100,
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3, .bNumConfigurations = 1};

enum { ITF_CDC = 0, ITF_CDC_DATA, ITF_TOTAL };
#define CONFIG_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)
static const uint8_t desc_config[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_LEN, 0, 100),
    TUD_CDC_DESCRIPTOR(ITF_CDC, 4, 0x81, 8, 0x02, 0x82, 64)};

const uint8_t *tud_descriptor_device_cb(void) { return (const uint8_t *)&desc_device; }
const uint8_t *tud_descriptor_configuration_cb(uint8_t index) { (void)index; return desc_config; }

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    static uint16_t buf[33];
    static char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    const char *s;
    if (index == 0) { buf[1] = 0x0409; buf[0] = (TUSB_DESC_STRING << 8) | 4; return buf; }
    switch (index) {
        case 1: s = "pico-usb-display"; break;
        case 2: s = "Pico2 display bridge"; break;
        case 3: pico_get_unique_board_id_string(serial, sizeof serial); s = serial; break;
        case 4: s = "Pico2 display bridge CDC"; break;
        default: return NULL;
    }
    uint8_t n = 0;
    while (s[n] && n < 32) { buf[1 + n] = s[n]; n++; }
    buf[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
    return buf;
}

// Opening the port at 1200 baud reboots into BOOTSEL (lets flash.sh skip the button).
#include "pico/bootrom.h"
void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const *p) {
    (void)itf;
    if (p->bit_rate == 1200) reset_usb_boot(0, 0);
}

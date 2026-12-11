/* One CDC-ACM serial port. VID/PID 1209:0001 is pid.codes' test ID (for development only). */
#include "tusb.h"
#include "usb_board.h"

static const tusb_desc_device_t dev_desc = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE, .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC, .bDeviceSubClass = MISC_SUBCLASS_COMMON, .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE, .idVendor = 0x1209, .idProduct = 0x0001, .bcdDevice = 0x0006,
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3, .bNumConfigurations = 1,
};

uint8_t const *tud_descriptor_device_cb(void) { usb_n_devdesc++; return (uint8_t const *)&dev_desc; }

enum { ITF_CDC = 0, ITF_CDC_DATA, ITF_TOTAL };
#define EP_NOTIF 0x81
#define EP_OUT   0x02
#define EP_IN    0x82
#define CONFIG_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)

static const uint8_t cfg_hs[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_LEN, 0x00, 100),
    TUD_CDC_DESCRIPTOR(ITF_CDC, 4, EP_NOTIF, 8, EP_OUT, EP_IN, 512),
};
static const uint8_t cfg_fs[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_LEN, 0x00, 100),
    TUD_CDC_DESCRIPTOR(ITF_CDC, 4, EP_NOTIF, 8, EP_OUT, EP_IN, 64),
};
static uint8_t other_speed[CONFIG_LEN];

static const tusb_desc_device_qualifier_t qualifier = {
    .bLength = sizeof(tusb_desc_device_qualifier_t), .bDescriptorType = TUSB_DESC_DEVICE_QUALIFIER,
    .bcdUSB = 0x0200, .bDeviceClass = TUSB_CLASS_MISC, .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD, .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .bNumConfigurations = 1, .bReserved = 0,
};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    usb_n_cfgdesc++;
    return tud_speed_get() == TUSB_SPEED_HIGH ? cfg_hs : cfg_fs;
}
uint8_t const *tud_descriptor_device_qualifier_cb(void) { return (uint8_t const *)&qualifier; }
uint8_t const *tud_descriptor_other_speed_configuration_cb(uint8_t index)
{
    (void)index;
    const uint8_t *src = tud_speed_get() == TUSB_SPEED_HIGH ? cfg_fs : cfg_hs;
    for (unsigned i = 0; i < CONFIG_LEN; i++) other_speed[i] = src[i];
    other_speed[1] = TUSB_DESC_OTHER_SPEED_CONFIG;
    return other_speed;
}

static const char *strings[] = {"", "Open Stomp", "Open Stomp custom firmware", "OS-LITE-0001", "Open Stomp status"};
static uint16_t str_buf[40];

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    uint8_t n;
    if (index == 0) {
        str_buf[1] = 0x0409;
        n = 1;
    } else {
        if (index >= sizeof strings / sizeof strings[0]) return 0;
        const char *s = strings[index];
        for (n = 0; s[n] && n < 39; n++) str_buf[1 + n] = (uint16_t)s[n];
    }
    str_buf[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
    return str_buf;
}

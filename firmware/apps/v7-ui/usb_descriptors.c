/* USB: a UAC2 audio interface shaped like stock's (analysis/usb-audio.md), the CDC-ACM serial port, and (v41) USB MIDI.
 * VID/PID 3962:2000 (build 70+): the pedal's own ID, as stock reports it ("JME STOMPBOX"); builds up to 69 used
 * 1209:0001, pid.codes' test ID. Stock has no serial port, so a serial port on 3962:2000 means Open Stomp. bcdDevice
 * differs from stock's 0x0101 so hosts that cache descriptors by ID and version read ours afresh.
 *   interfaces 0..2: audio (control, capture stream, playback stream), interfaces 3..4: CDC, 5..6: MIDI (MIDI 1.0
 *   class: its own audio control interface + MIDI streaming, one cable, in an IAD so Windows keeps the two together)
 *   endpoints: 0x01 OUT playback, 0x81 IN its feedback, 0x83 IN capture; CDC 0x84 notify, 0x02 / 0x82 data;
 *   MIDI 0x05 / 0x85 (bulk)
 * Entities as stock: clock 16; capture: input terminal 1 (mic) -> feature unit 2 -> output terminal 3 (USB);
 * playback: input terminal 4 (USB) -> feature unit 5 -> output terminal 6 (speaker). */
#include "tusb.h"
#include "usb_board.h"
#include "usb_audio.h"

static const tusb_desc_device_t dev_desc = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE, .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC, .bDeviceSubClass = MISC_SUBCLASS_COMMON, .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE, .idVendor = 0x3962, .idProduct = 0x2000, .bcdDevice = 0x0010,   /* (bumped on interface or ID changes: v41, build 70) */
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3, .bNumConfigurations = 1,
};

uint8_t const *tud_descriptor_device_cb(void) { usb_n_devdesc++; return (uint8_t const *)&dev_desc; }

enum { ITF_AC = 0, ITF_AS_IN, ITF_AS_OUT, ITF_CDC, ITF_CDC_DATA, ITF_MIDI, ITF_MIDI_MS, ITF_TOTAL };
#define EP_AUD_OUT 0x01
#define EP_AUD_FB  0x81
#define EP_AUD_IN  0x83
#define EP_NOTIF   0x84
#define EP_OUT     0x02
#define EP_IN      0x82
#define EP_MIDI_OUT 0x05
#define EP_MIDI_IN  0x85
#define MIDI_IAD(_itf) 8, TUSB_DESC_INTERFACE_ASSOCIATION, _itf, 2, TUSB_CLASS_AUDIO, AUDIO_SUBCLASS_CONTROL, 0, 0
#define CONFIG_LEN (TUD_CONFIG_DESC_LEN + USB_AUDIO_DESC_LEN + TUD_CDC_DESC_LEN + 8 + TUD_MIDI_DESC_LEN)

#define CLK_CTRL  ((AUDIO20_CTRL_RW << AUDIO20_CLOCK_SOURCE_CTRL_CLK_FRQ_POS) | (AUDIO20_CTRL_R << AUDIO20_CLOCK_SOURCE_CTRL_CLK_VAL_POS))
#define FU_CTRL   ((AUDIO20_CTRL_RW << AUDIO20_FEATURE_UNIT_CTRL_MUTE_POS) | (AUDIO20_CTRL_RW << AUDIO20_FEATURE_UNIT_CTRL_VOLUME_POS))
#define CH_CFG    (AUDIO20_CHANNEL_CONFIG_FRONT_LEFT | AUDIO20_CHANNEL_CONFIG_FRONT_RIGHT)
#define ISO_ASYNC ((uint8_t)TUSB_XFER_ISOCHRONOUS | (uint8_t)TUSB_ISO_EP_ATT_ASYNCHRONOUS | (uint8_t)TUSB_ISO_EP_ATT_DATA)

/* _iv: endpoint interval (HS 4 = 8 microframes = 1 ms, FS 1 = 1 ms); _fb: feedback size (HS 4, FS 3) */
#define AUDIO_FUNCTION(_iv, _fb)                                                                                     \
    TUD_AUDIO20_DESC_IAD(ITF_AC, 3, 0),                                                                              \
    TUD_AUDIO20_DESC_STD_AC(ITF_AC, 0, 0),                                                                           \
    TUD_AUDIO20_DESC_CS_AC(0x0200, AUDIO20_FUNC_IO_BOX, USB_AUDIO_AC_BODY_LEN, 0x00),                     \
    TUD_AUDIO20_DESC_CLK_SRC(UA_CLOCK, AUDIO20_CLOCK_SOURCE_ATT_INT_FIX_CLK, CLK_CTRL, 0, 0),                         \
    TUD_AUDIO20_DESC_INPUT_TERM(UA_IT_MIC, AUDIO_TERM_TYPE_IN_GENERIC_MIC, 0, UA_CLOCK, USB_AUDIO_CH, CH_CFG, 0, 0, 0), \
    TUD_AUDIO20_DESC_FEATURE_UNIT(UA_FU_REC, UA_IT_MIC, 0, FU_CTRL, FU_CTRL, FU_CTRL),                                 \
    TUD_AUDIO20_DESC_OUTPUT_TERM(UA_OT_USB, AUDIO_TERM_TYPE_USB_STREAMING, 0, UA_FU_REC, UA_CLOCK, 0, 0),              \
    TUD_AUDIO20_DESC_INPUT_TERM(UA_IT_USB, AUDIO_TERM_TYPE_USB_STREAMING, 0, UA_CLOCK, USB_AUDIO_CH, CH_CFG, 0, 0, 0), \
    TUD_AUDIO20_DESC_FEATURE_UNIT(UA_FU_PLAY, UA_IT_USB, 0, FU_CTRL, FU_CTRL, FU_CTRL),                                \
    TUD_AUDIO20_DESC_OUTPUT_TERM(UA_OT_SPK, AUDIO_TERM_TYPE_OUT_GENERIC_SPEAKER, 0, UA_FU_PLAY, UA_CLOCK, 0, 0),       \
    /* capture: interface 1, alt 0 = idle, alt 1 = streaming */                                                      \
    TUD_AUDIO20_DESC_STD_AS_INT(ITF_AS_IN, 0, 0, 0),                                                                 \
    TUD_AUDIO20_DESC_STD_AS_INT(ITF_AS_IN, 1, 1, 0),                                                                 \
    TUD_AUDIO20_DESC_CS_AS_INT(UA_OT_USB, AUDIO20_CTRL_NONE, AUDIO20_FORMAT_TYPE_I, AUDIO20_DATA_FORMAT_TYPE_I_PCM,   \
                               USB_AUDIO_CH, CH_CFG, 0),                                                             \
    TUD_AUDIO20_DESC_TYPE_I_FORMAT(USB_AUDIO_SUBSLOT, USB_AUDIO_BITS),                                               \
    TUD_AUDIO20_DESC_STD_AS_ISO_EP(EP_AUD_IN, ISO_ASYNC, USB_AUDIO_EP_SZ, _iv),                                      \
    TUD_AUDIO20_DESC_CS_AS_ISO_EP(AUDIO20_CS_AS_ISO_DATA_EP_ATT_NON_MAX_PACKETS_OK, AUDIO20_CTRL_NONE, 0, 0),        \
    /* playback: interface 2, alt 0 = idle, alt 1 = streaming with the feedback endpoint */                          \
    TUD_AUDIO20_DESC_STD_AS_INT(ITF_AS_OUT, 0, 0, 0),                                                                \
    TUD_AUDIO20_DESC_STD_AS_INT(ITF_AS_OUT, 1, 2, 0),                                                                \
    TUD_AUDIO20_DESC_CS_AS_INT(UA_IT_USB, AUDIO20_CTRL_NONE, AUDIO20_FORMAT_TYPE_I, AUDIO20_DATA_FORMAT_TYPE_I_PCM,   \
                               USB_AUDIO_CH, CH_CFG, 0),                                                             \
    TUD_AUDIO20_DESC_TYPE_I_FORMAT(USB_AUDIO_SUBSLOT, USB_AUDIO_BITS),                                               \
    TUD_AUDIO20_DESC_STD_AS_ISO_EP(EP_AUD_OUT, ISO_ASYNC, USB_AUDIO_EP_SZ, _iv),                                     \
    TUD_AUDIO20_DESC_CS_AS_ISO_EP(AUDIO20_CS_AS_ISO_DATA_EP_ATT_NON_MAX_PACKETS_OK, AUDIO20_CTRL_NONE, 0, 0),        \
    TUD_AUDIO20_DESC_STD_AS_ISO_FB_EP(EP_AUD_FB, _fb, _iv)

static const uint8_t cfg_hs[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_LEN, 0x00, 100),
    AUDIO_FUNCTION(4, 4),
    TUD_CDC_DESCRIPTOR(ITF_CDC, 4, EP_NOTIF, 8, EP_OUT, EP_IN, 512),
    MIDI_IAD(ITF_MIDI),
    TUD_MIDI_DESCRIPTOR(ITF_MIDI, 5, EP_MIDI_OUT, EP_MIDI_IN, 512),
};
static const uint8_t cfg_fs[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_LEN, 0x00, 100),
    AUDIO_FUNCTION(1, 3),
    TUD_CDC_DESCRIPTOR(ITF_CDC, 4, EP_NOTIF, 8, EP_OUT, EP_IN, 64),
    MIDI_IAD(ITF_MIDI),
    TUD_MIDI_DESCRIPTOR(ITF_MIDI, 5, EP_MIDI_OUT, EP_MIDI_IN, 64),
};
_Static_assert(sizeof cfg_hs == CONFIG_LEN && sizeof cfg_fs == CONFIG_LEN, "descriptor length (tusb_config.h)");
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

static const char *strings[] = {"", "Open Stomp", "Open Stomp custom firmware", "OS-LITE-0001", "Open Stomp status", "Open Stomp MIDI"};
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

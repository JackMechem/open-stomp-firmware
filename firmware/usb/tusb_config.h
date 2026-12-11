#pragma once
#define CFG_TUSB_MCU              OPT_MCU_MIMXRT1XXX
#define CFG_TUSB_OS               OPT_OS_NONE
#define CFG_TUSB_DEBUG            0
#define CFG_TUD_ENABLED           1
#define BOARD_TUD_RHPORT          0
#define CFG_TUSB_RHPORT0_MODE     (OPT_MODE_DEVICE | OPT_MODE_HIGH_SPEED)
#define CFG_TUD_MAX_SPEED         OPT_MODE_HIGH_SPEED
/* USB DMA structures live in OCRAM (0x20200000, the RAM SORAN's loader uses for its framebuffer):
 * v6 had them in DTCM and the host's first request was never answered. Caches are off after the
 * boot program, so no maintenance is needed. */
#define CFG_TUSB_MEM_SECTION      __attribute__((section(".usbram")))
#define CFG_TUD_MEM_DCACHE_ENABLE 0
#define CFG_TUD_ENDPOINT0_SIZE    64
#define CFG_TUD_CDC               1
#define CFG_TUD_MSC               0
#define CFG_TUD_HID               0
#define CFG_TUD_MIDI              1      /* v41: USB MIDI 1.0, one cable (endpoints 0x05 / 0x85) */
#define CFG_TUD_VENDOR            0
#define CFG_TUD_CDC_RX_BUFSIZE    512
#define CFG_TUD_CDC_TX_BUFSIZE    2048
#define CFG_TUD_CDC_EP_BUFSIZE    512
#define CFG_TUD_MIDI_EP_BUFSIZE   512    /* (high speed bulk: 512-byte packets; DMA buffers in .usbram) */
#define CFG_TUD_MIDI_RX_BUFSIZE   512    /* >= one high speed packet: else the OUT endpoint is never armed (SET_CONFIGURATION stalls) */
#define CFG_TUD_MIDI_TX_BUFSIZE   256

/* Controller bus setup as the stock firmware runs it (live register read, logs/regs-stock-usb.txt):
 * SBUSCFG = 2 (INCR8 bursts) instead of TinyUSB's 7, and USBMODE.SLOM (setup lockout off).
 * Applied by TinyUSB right after it sets device mode in its controller reset. */
#define CI_HS_SET_AHB_BURST(_p)  (CI_HS_REG(_p)->SBUSCFG = 2, CI_HS_REG(_p)->USBMODE |= (1u << 3))

/* USB audio (UAC2), shaped like stock's (analysis/usb-audio.md): 48 kHz, 2 in / 2 out, 24-bit in 4-byte
 * subslots, one packet per 1 ms, max 49 frames (392 bytes). Playback is asynchronous with an explicit
 * feedback endpoint (FIFO-count method: TinyUSB holds the playback FIFO near half full). Recording packets
 * are 47/48/49 frames from the FIFO level (flow control). Transfers complete in the USB interrupt, so the
 * main loop's pace (LCD, flash) doesn't matter to audio. Software FIFOs are CPU-only (DTCM); the
 * endpoints' linear buffers are DMA buffers (CFG_TUSB_MEM_SECTION, OCRAM). */
#define CFG_TUD_AUDIO                         1
#define USB_AUDIO_RATE                        48000
#define USB_AUDIO_CH                          2
#define USB_AUDIO_SUBSLOT                     4
#define USB_AUDIO_BITS                        24
#define USB_AUDIO_EP_SZ                       ((USB_AUDIO_RATE / 1000 + 1) * USB_AUDIO_CH * USB_AUDIO_SUBSLOT)   /* 392 */
#define CFG_TUD_AUDIO_CTRL_BUF_SZ             64
#define CFG_TUD_AUDIO_ENABLE_EP_IN            1
#define CFG_TUD_AUDIO_FUNC_1_EP_IN_SZ_MAX     USB_AUDIO_EP_SZ
#define CFG_TUD_AUDIO_FUNC_1_EP_IN_SW_BUF_SZ  2048       /* >= 4 nominal packets (flow control) */
#define CFG_TUD_AUDIO_EP_IN_FLOW_CONTROL      1
#define CFG_TUD_AUDIO_ENABLE_EP_OUT           1
#define CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX    USB_AUDIO_EP_SZ
#define CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ (8 * USB_AUDIO_EP_SZ)   /* held near half: ~4 ms */
#define CFG_TUD_AUDIO_ENABLE_FEEDBACK_EP      1

/* The audio function's descriptor length, for the apps' usb_descriptors.c (checked there with _Static_assert):
 * IAD, AC (std + cs), clock, 2 x (input terminal, feature unit, output terminal), capture AS alt 0/1, playback
 * AS alt 0/1 with the feedback endpoint. */
#define USB_AUDIO_FU2_LEN                     (6 + (USB_AUDIO_CH + 1) * 4)
#define USB_AUDIO_AC_BODY_LEN                 (8 + 2 * (17 + USB_AUDIO_FU2_LEN + 12))
#define USB_AUDIO_DESC_LEN                    (8 + 9 + 9 + USB_AUDIO_AC_BODY_LEN + \
                                               9 + 9 + 16 + 6 + 7 + 8 + \
                                               9 + 9 + 16 + 6 + 7 + 8 + 7)

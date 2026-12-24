/* Pixel-crisp RGB565 software renderer for Performance Home, Chain View and modal overlays.
 * Uses pure integer arithmetic, no heap allocation and no libc calls so it compiles identically
 * under freestanding ARM GCC (-ffreestanding -nostdlib -Werror) and desktop ui_preview. */
#include "ui_home_custom.h"
#include "lcd.h"
#include "ui_custom_screens.h"

/* ---- 12 Curated RGB565 palettes (6 dark + 6 light) ------------------------------------------- */
static const ui_custom_theme_t UI_CUSTOM_RO custom_themes[UI_CTHEME_COUNT] = {
    /* 6 Dark themes */
    {
        "Obsidian Cyan", false, false,
        UI_RGB565(0x0A, 0x0C, 0x10), UI_RGB565(0x15, 0x19, 0x22),
        UI_RGB565(0x1E, 0x24, 0x33), UI_RGB565(0x2A, 0x32, 0x44),
        UI_RGB565(0x22, 0xD3, 0xEE), UI_RGB565(0xF5, 0x9E, 0x0B), UI_RGB565(0x3B, 0x27, 0x06),
        UI_RGB565(0xF1, 0xF5, 0xF9), UI_RGB565(0x7C, 0x87, 0x9C), UI_RGB565(0x3E, 0x46, 0x56),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xF4, 0x3F, 0x5E)
    },
    {
        "Studio Amber", false, false,
        UI_RGB565(0x0C, 0x0A, 0x09), UI_RGB565(0x1A, 0x16, 0x14),
        UI_RGB565(0x26, 0x20, 0x1C), UI_RGB565(0x3B, 0x31, 0x2B),
        UI_RGB565(0xF5, 0x9E, 0x0B), UI_RGB565(0x38, 0xBD, 0xF8), UI_RGB565(0x0C, 0x2D, 0x42),
        UI_RGB565(0xFA, 0xF8, 0xF5), UI_RGB565(0x9A, 0x8F, 0x86), UI_RGB565(0x4A, 0x40, 0x3A),
        UI_RGB565(0x22, 0xC5, 0x5E), UI_RGB565(0xEF, 0x44, 0x44)
    },
    {
        "OLED Mono", false, true,
        UI_RGB565(0x00, 0x00, 0x00), UI_RGB565(0x11, 0x11, 0x11),
        UI_RGB565(0x1D, 0x1D, 0x1D), UI_RGB565(0x33, 0x33, 0x33),
        UI_RGB565(0xFF, 0xFF, 0xFF), UI_RGB565(0xD4, 0xD4, 0xD8), UI_RGB565(0x27, 0x27, 0x2A),
        UI_RGB565(0xFF, 0xFF, 0xFF), UI_RGB565(0x88, 0x88, 0x88), UI_RGB565(0x44, 0x44, 0x44),
        UI_RGB565(0xD4, 0xD4, 0xD8), UI_RGB565(0xF4, 0x3F, 0x5E)
    },
    {
        "Emerald Stage", false, false,
        UI_RGB565(0x07, 0x0D, 0x0B), UI_RGB565(0x11, 0x1E, 0x19),
        UI_RGB565(0x19, 0x2B, 0x24), UI_RGB565(0x26, 0x42, 0x37),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xFB, 0xBF, 0x24), UI_RGB565(0x3D, 0x2E, 0x06),
        UI_RGB565(0xEC, 0xFD, 0xF5), UI_RGB565(0x6E, 0x93, 0x85), UI_RGB565(0x34, 0x4D, 0x43),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        "Crimson Night", false, false,
        UI_RGB565(0x0B, 0x07, 0x09), UI_RGB565(0x17, 0x0E, 0x12),
        UI_RGB565(0x24, 0x16, 0x1D), UI_RGB565(0x3E, 0x25, 0x31),
        UI_RGB565(0xF4, 0x3F, 0x5E), UI_RGB565(0xFB, 0x92, 0x3C), UI_RGB565(0x38, 0x1A, 0x09),
        UI_RGB565(0xFC, 0xE7, 0xF3), UI_RGB565(0xA6, 0x7C, 0x8E), UI_RGB565(0x4D, 0x33, 0x3F),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        "Nordic Slate", false, false,
        UI_RGB565(0x11, 0x16, 0x1F), UI_RGB565(0x1A, 0x22, 0x30),
        UI_RGB565(0x24, 0x2E, 0x40), UI_RGB565(0x36, 0x44, 0x5C),
        UI_RGB565(0x7D, 0xD3, 0xFC), UI_RGB565(0xFB, 0xBF, 0x24), UI_RGB565(0x36, 0x2B, 0x10),
        UI_RGB565(0xE8, 0xEF, 0xF7), UI_RGB565(0x8F, 0xA1, 0xB8), UI_RGB565(0x4A, 0x58, 0x70),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xF8, 0x71, 0x71)
    },
    /* 6 Light themes */
    {
        "Daylight Pure", true, false,
        UI_RGB565(0xF8, 0xFA, 0xFC), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xE2, 0xE8, 0xF0), UI_RGB565(0x94, 0xA3, 0xB8),
        UI_RGB565(0x02, 0x84, 0xC7), UI_RGB565(0xD9, 0x77, 0x06), UI_RGB565(0xFE, 0xF3, 0xC7),
        UI_RGB565(0x0F, 0x17, 0x2A), UI_RGB565(0x47, 0x55, 0x69), UI_RGB565(0x94, 0xA3, 0xB8),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xDC, 0x26, 0x26)
    },
    {
        "Tweed Paper", true, false,
        UI_RGB565(0xF5, 0xEF, 0xE4), UI_RGB565(0xFC, 0xF9, 0xF2),
        UI_RGB565(0xEA, 0xE0, 0xCE), UI_RGB565(0xC2, 0xB2, 0x98),
        UI_RGB565(0xB4, 0x53, 0x09), UI_RGB565(0x0F, 0x76, 0x6E), UI_RGB565(0xCC, 0xFB, 0xF1),
        UI_RGB565(0x29, 0x1F, 0x16), UI_RGB565(0x6E, 0x5E, 0x4E), UI_RGB565(0xA8, 0x97, 0x82),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xB9, 0x1C, 0x1C)
    },
    {
        "Braun Lab", true, false,
        UI_RGB565(0xE9, 0xED, 0xF2), UI_RGB565(0xF6, 0xF8, 0xFA),
        UI_RGB565(0xDC, 0xE2, 0xEA), UI_RGB565(0xAE, 0xB8, 0xC6),
        UI_RGB565(0xEA, 0x58, 0x0C), UI_RGB565(0x02, 0x84, 0xC7), UI_RGB565(0xE0, 0xF2, 0xFE),
        UI_RGB565(0x18, 0x1C, 0x22), UI_RGB565(0x5B, 0x65, 0x74), UI_RGB565(0x97, 0xA2, 0xB2),
        UI_RGB565(0x16, 0xA3, 0x4A), UI_RGB565(0xDC, 0x26, 0x26)
    },
    {
        "Retro LCD", true, false,
        UI_RGB565(0xD8, 0xE2, 0xD0), UI_RGB565(0xE4, 0xEC, 0xDD),
        UI_RGB565(0xC6, 0xD4, 0xBC), UI_RGB565(0x89, 0x9E, 0x7F),
        UI_RGB565(0x16, 0x65, 0x34), UI_RGB565(0xB4, 0x53, 0x09), UI_RGB565(0xED, 0xE2, 0xC8),
        UI_RGB565(0x14, 0x22, 0x16), UI_RGB565(0x45, 0x5C, 0x47), UI_RGB565(0x7F, 0x94, 0x7E),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xB9, 0x1C, 0x1C)
    },
    {
        "Solarized Light", true, false,
        UI_RGB565(0xFD, 0xF6, 0xE3), UI_RGB565(0xEE, 0xE8, 0xD5),
        UI_RGB565(0xE4, 0xDD, 0xC8), UI_RGB565(0xB8, 0xB0, 0x9C),
        UI_RGB565(0x26, 0x8B, 0xD2), UI_RGB565(0xCB, 0x4B, 0x16), UI_RGB565(0xF6, 0xE2, 0xD3),
        UI_RGB565(0x07, 0x36, 0x42), UI_RGB565(0x58, 0x6E, 0x75), UI_RGB565(0x93, 0xA1, 0xA1),
        UI_RGB565(0x2A, 0xA1, 0x98), UI_RGB565(0xDC, 0x32, 0x2F)
    },
    {
        "E-Ink Mono", true, true,
        UI_RGB565(0xF4, 0xF4, 0xF5), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xE4, 0xE4, 0xE7), UI_RGB565(0xA1, 0xA1, 0xAA),
        UI_RGB565(0x09, 0x09, 0x0B), UI_RGB565(0x27, 0x27, 0x2A), UI_RGB565(0xE4, 0xE4, 0xE7),
        UI_RGB565(0x09, 0x09, 0x0B), UI_RGB565(0x52, 0x52, 0x5B), UI_RGB565(0xA1, 0xA1, 0xAA),
        UI_RGB565(0x18, 0x18, 0x1B), UI_RGB565(0xDC, 0x26, 0x26)
    },
    /* 5 New Dark themes */
    {
        "Midnight Violet", false, false,
        UI_RGB565(0x0B, 0x09, 0x14), UI_RGB565(0x16, 0x12, 0x28),
        UI_RGB565(0x22, 0x1B, 0x3D), UI_RGB565(0x3A, 0x2F, 0x63),
        UI_RGB565(0xC0, 0x84, 0xFC), UI_RGB565(0x38, 0xBD, 0xF8), UI_RGB565(0x0D, 0x29, 0x40),
        UI_RGB565(0xF5, 0xF3, 0xFF), UI_RGB565(0x9C, 0x92, 0xBD), UI_RGB565(0x54, 0x4B, 0x73),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        "Tokyo Neon", false, false,
        UI_RGB565(0x09, 0x0B, 0x12), UI_RGB565(0x13, 0x18, 0x26),
        UI_RGB565(0x1D, 0x25, 0x3A), UI_RGB565(0x32, 0x3F, 0x61),
        UI_RGB565(0xFF, 0x3D, 0x8B), UI_RGB565(0x22, 0xD3, 0xEE), UI_RGB565(0x0A, 0x2F, 0x3D),
        UI_RGB565(0xF8, 0xFA, 0xFC), UI_RGB565(0x8D, 0x9B, 0xB5), UI_RGB565(0x4A, 0x55, 0x6E),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xF4, 0x3F, 0x5E)
    },
    {
        "Vintage Tube", false, false,
        UI_RGB565(0x11, 0x0C, 0x09), UI_RGB565(0x1E, 0x15, 0x10),
        UI_RGB565(0x2C, 0x1F, 0x18), UI_RGB565(0x4A, 0x34, 0x28),
        UI_RGB565(0xFF, 0x7A, 0x1A), UI_RGB565(0xFB, 0xBF, 0x24), UI_RGB565(0x3D, 0x2B, 0x08),
        UI_RGB565(0xFA, 0xF3, 0xEB), UI_RGB565(0xAD, 0x95, 0x82), UI_RGB565(0x61, 0x4E, 0x40),
        UI_RGB565(0x4A, 0xDE, 0x80), UI_RGB565(0xEF, 0x44, 0x44)
    },
    {
        "Cyber Lime", false, false,
        UI_RGB565(0x09, 0x0D, 0x0A), UI_RGB565(0x12, 0x1A, 0x14),
        UI_RGB565(0x1B, 0x28, 0x1E), UI_RGB565(0x2D, 0x44, 0x33),
        UI_RGB565(0xA3, 0xE6, 0x35), UI_RGB565(0x2D, 0xD4, 0xBF), UI_RGB565(0x0B, 0x36, 0x30),
        UI_RGB565(0xF0, 0xFD, 0xF4), UI_RGB565(0x81, 0xA3, 0x8A), UI_RGB565(0x41, 0x5E, 0x48),
        UI_RGB565(0x22, 0xC5, 0x5E), UI_RGB565(0xF8, 0x71, 0x71)
    },
    {
        "Abyssal Gold", false, false,
        UI_RGB565(0x07, 0x0D, 0x17), UI_RGB565(0x0F, 0x1A, 0x2C),
        UI_RGB565(0x17, 0x27, 0x42), UI_RGB565(0x29, 0x41, 0x6B),
        UI_RGB565(0xFA, 0xCC, 0x15), UI_RGB565(0x60, 0xA5, 0xFA), UI_RGB565(0x13, 0x29, 0x4B),
        UI_RGB565(0xF1, 0xF5, 0xF9), UI_RGB565(0x84, 0x9B, 0xBF), UI_RGB565(0x42, 0x56, 0x78),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    /* 5 New Light themes */
    {
        "Studio Mint", true, false,
        UI_RGB565(0xEA, 0xF5, 0xF1), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xD5, 0xEB, 0xE3), UI_RGB565(0x93, 0xC2, 0xB1),
        UI_RGB565(0x04, 0x78, 0x57), UI_RGB565(0xD9, 0x77, 0x06), UI_RGB565(0xFE, 0xF3, 0xC7),
        UI_RGB565(0x0B, 0x22, 0x1B), UI_RGB565(0x3E, 0x6B, 0x5D), UI_RGB565(0x82, 0xA8, 0x9C),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xDC, 0x26, 0x26)
    },
    {
        "Nordic Ice", true, false,
        UI_RGB565(0xEE, 0xF4, 0xFA), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xDC, 0xE7, 0xF3), UI_RGB565(0x9B, 0xB2, 0xCC),
        UI_RGB565(0x1D, 0x4E, 0xD8), UI_RGB565(0xEA, 0x58, 0x0C), UI_RGB565(0xFF, 0xED, 0xD5),
        UI_RGB565(0x0F, 0x17, 0x2A), UI_RGB565(0x47, 0x5A, 0x75), UI_RGB565(0x8C, 0xA0, 0xBA),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xDC, 0x26, 0x26)
    },
    {
        "Sunset Sand", true, false,
        UI_RGB565(0xFB, 0xF2, 0xE6), UI_RGB565(0xFF, 0xFB, 0xF5),
        UI_RGB565(0xEF, 0xE0, 0xCC), UI_RGB565(0xC9, 0xB0, 0x93),
        UI_RGB565(0xC2, 0x41, 0x0C), UI_RGB565(0x43, 0x38, 0xCA), UI_RGB565(0xE0, 0xE7, 0xFF),
        UI_RGB565(0x23, 0x17, 0x10), UI_RGB565(0x6E, 0x56, 0x47), UI_RGB565(0xA8, 0x91, 0x80),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xB9, 0x1C, 0x1C)
    },
    {
        "Lavender Mist", true, false,
        UI_RGB565(0xF3, 0xF0, 0xFA), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xE4, 0xDC, 0xF5), UI_RGB565(0xB2, 0xA2, 0xD4),
        UI_RGB565(0x6D, 0x28, 0xD9), UI_RGB565(0xBE, 0x18, 0x5D), UI_RGB565(0xFC, 0xE7, 0xF3),
        UI_RGB565(0x1E, 0x13, 0x33), UI_RGB565(0x5A, 0x4B, 0x7A), UI_RGB565(0x9B, 0x8E, 0xB8),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xDC, 0x26, 0x26)
    },
    {
        "Desert Sage", true, false,
        UI_RGB565(0xED, 0xF0, 0xE6), UI_RGB565(0xF8, 0xFA, 0xF4),
        UI_RGB565(0xDC, 0xE2, 0xCE), UI_RGB565(0xA1, 0xAD, 0x8C),
        UI_RGB565(0x3F, 0x62, 0x12), UI_RGB565(0xB4, 0x53, 0x09), UI_RGB565(0xFE, 0xF3, 0xC7),
        UI_RGB565(0x1A, 0x22, 0x13), UI_RGB565(0x4E, 0x5B, 0x42), UI_RGB565(0x8B, 0x96, 0x7E),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xB9, 0x1C, 0x1C)
    },
    /* 4 Catppuccin official themes (Latte light + Frappe/Macchiato/Mocha dark) */
    {
        "Catppuccin Latte", true, false,
        UI_RGB565(0xEF, 0xF1, 0xF5), UI_RGB565(0xDC, 0xE0, 0xE8),
        UI_RGB565(0xCC, 0xD0, 0xDA), UI_RGB565(0x9C, 0xA0, 0xB0),
        UI_RGB565(0x88, 0x39, 0xEF), UI_RGB565(0xDF, 0x8E, 0x1D), UI_RGB565(0xF5, 0xE6, 0xC8),
        UI_RGB565(0x4C, 0x4F, 0x69), UI_RGB565(0x6C, 0x6F, 0x85), UI_RGB565(0x9C, 0xA0, 0xB0),
        UI_RGB565(0x40, 0xA0, 0x2B), UI_RGB565(0xD2, 0x0F, 0x39)
    },
    {
        "Catppuccin Frappe", false, false,
        UI_RGB565(0x30, 0x34, 0x46), UI_RGB565(0x41, 0x45, 0x59),
        UI_RGB565(0x51, 0x57, 0x6D), UI_RGB565(0x62, 0x68, 0x80),
        UI_RGB565(0x81, 0xC8, 0xBE), UI_RGB565(0xE5, 0xC8, 0x90), UI_RGB565(0x42, 0x3A, 0x28),
        UI_RGB565(0xC6, 0xD0, 0xF5), UI_RGB565(0xA5, 0xAD, 0xCE), UI_RGB565(0x73, 0x79, 0x94),
        UI_RGB565(0xA6, 0xD1, 0x89), UI_RGB565(0xE7, 0x82, 0x84)
    },
    {
        "Catppuccin Macchiato", false, false,
        UI_RGB565(0x24, 0x27, 0x3A), UI_RGB565(0x36, 0x3A, 0x4F),
        UI_RGB565(0x49, 0x4D, 0x64), UI_RGB565(0x5B, 0x60, 0x78),
        UI_RGB565(0x8A, 0xAD, 0xF4), UI_RGB565(0xEE, 0xD4, 0x9F), UI_RGB565(0x3E, 0x37, 0x26),
        UI_RGB565(0xCA, 0xD3, 0xF5), UI_RGB565(0xA5, 0xAD, 0xCB), UI_RGB565(0x6E, 0x73, 0x8D),
        UI_RGB565(0xA6, 0xDA, 0x95), UI_RGB565(0xED, 0x87, 0x96)
    },
    {
        "Catppuccin Mocha", false, false,
        UI_RGB565(0x1E, 0x1E, 0x2E), UI_RGB565(0x31, 0x32, 0x44),
        UI_RGB565(0x45, 0x47, 0x5A), UI_RGB565(0x58, 0x5B, 0x70),
        UI_RGB565(0xCB, 0xA6, 0xF7), UI_RGB565(0xF9, 0xE2, 0xAF), UI_RGB565(0x3D, 0x35, 0x22),
        UI_RGB565(0xCD, 0xD6, 0xF4), UI_RGB565(0xA6, 0xAD, 0xC8), UI_RGB565(0x6C, 0x70, 0x86),
        UI_RGB565(0xA6, 0xE3, 0xA1), UI_RGB565(0xF3, 0x8B, 0xA8)
    },
    /* 2 Lofi 8-bit palettes */
    {
        "Cozy CRT", false, false,
        UI_RGB565(0x19, 0x17, 0x24), UI_RGB565(0x26, 0x23, 0x3A),
        UI_RGB565(0x31, 0x2E, 0x47), UI_RGB565(0x6E, 0x6A, 0x86),
        UI_RGB565(0x9C, 0xCF, 0xD8), UI_RGB565(0xF6, 0xC1, 0x77), UI_RGB565(0x3A, 0x2B, 0x18),
        UI_RGB565(0xFA, 0xF4, 0xED), UI_RGB565(0xB4, 0xB0, 0xCA), UI_RGB565(0x6E, 0x6A, 0x86),
        UI_RGB565(0x8B, 0xE9, 0xB5), UI_RGB565(0xEB, 0x6F, 0x92)
    },
    {
        "DMG Olive", true, true,
        UI_RGB565(0x8B, 0xAC, 0x0F), UI_RGB565(0x9B, 0xBC, 0x0F),
        UI_RGB565(0x7F, 0x9E, 0x12), UI_RGB565(0x30, 0x62, 0x30),
        UI_RGB565(0x0F, 0x38, 0x0F), UI_RGB565(0x30, 0x62, 0x30), UI_RGB565(0x7F, 0x9E, 0x12),
        UI_RGB565(0x0F, 0x38, 0x0F), UI_RGB565(0x30, 0x62, 0x30), UI_RGB565(0x49, 0x6E, 0x24),
        UI_RGB565(0x0F, 0x38, 0x0F), UI_RGB565(0x0F, 0x38, 0x0F)
    }
};

static uint8_t cur_style UI_CUSTOM_OCRAM;
UI_CUSTOM_COLD uint8_t ui_custom_get_style(void) { return cur_style; }
UI_CUSTOM_COLD void ui_custom_set_style(uint8_t idx)
{
    cur_style = (idx < UI_CSTYLE_COUNT) ? idx : UI_CSTYLE_AEON;
}

/* ---- 5x7 crisp bitmap font (ASCII 0x20..0x5F, 5 vertical column masks of 7 bits) --------------- */
static const uint8_t UI_CUSTOM_RO font5x7[64][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, /* ' ' */
    {0x00, 0x00, 0x5F, 0x00, 0x00}, /* '!' */
    {0x00, 0x07, 0x00, 0x07, 0x00}, /* '"' */
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, /* '#' */
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, /* '$' */
    {0x23, 0x13, 0x08, 0x64, 0x62}, /* '%' */
    {0x36, 0x49, 0x55, 0x22, 0x50}, /* '&' */
    {0x00, 0x05, 0x03, 0x00, 0x00}, /* '\'' */
    {0x00, 0x1C, 0x22, 0x41, 0x00}, /* '(' */
    {0x00, 0x41, 0x22, 0x1C, 0x00}, /* ')' */
    {0x14, 0x08, 0x3E, 0x08, 0x14}, /* '*' */
    {0x08, 0x08, 0x3E, 0x08, 0x08}, /* '+' */
    {0x00, 0x50, 0x30, 0x00, 0x00}, /* ',' */
    {0x08, 0x08, 0x08, 0x08, 0x08}, /* '-' */
    {0x00, 0x60, 0x60, 0x00, 0x00}, /* '.' */
    {0x20, 0x10, 0x08, 0x04, 0x02}, /* '/' */
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, /* '0' */
    {0x00, 0x42, 0x7F, 0x40, 0x00}, /* '1' */
    {0x42, 0x61, 0x51, 0x49, 0x46}, /* '2' */
    {0x21, 0x41, 0x45, 0x4B, 0x31}, /* '3' */
    {0x18, 0x14, 0x12, 0x7F, 0x10}, /* '4' */
    {0x27, 0x45, 0x45, 0x45, 0x39}, /* '5' */
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, /* '6' */
    {0x01, 0x71, 0x09, 0x05, 0x03}, /* '7' */
    {0x36, 0x49, 0x49, 0x49, 0x36}, /* '8' */
    {0x06, 0x49, 0x49, 0x29, 0x1E}, /* '9' */
    {0x00, 0x36, 0x36, 0x00, 0x00}, /* ':' */
    {0x00, 0x56, 0x36, 0x00, 0x00}, /* ';' */
    {0x08, 0x14, 0x22, 0x41, 0x00}, /* '<' */
    {0x14, 0x14, 0x14, 0x14, 0x14}, /* '=' */
    {0x00, 0x41, 0x22, 0x14, 0x08}, /* '>' */
    {0x02, 0x01, 0x51, 0x09, 0x06}, /* '?' */
    {0x32, 0x49, 0x79, 0x41, 0x3E}, /* '@' */
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, /* 'A' */
    {0x7F, 0x49, 0x49, 0x49, 0x36}, /* 'B' */
    {0x3E, 0x41, 0x41, 0x41, 0x22}, /* 'C' */
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, /* 'D' */
    {0x7F, 0x49, 0x49, 0x49, 0x41}, /* 'E' */
    {0x7F, 0x09, 0x09, 0x09, 0x01}, /* 'F' */
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, /* 'G' */
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, /* 'H' */
    {0x00, 0x41, 0x7F, 0x41, 0x00}, /* 'I' */
    {0x20, 0x40, 0x41, 0x3F, 0x01}, /* 'J' */
    {0x7F, 0x08, 0x14, 0x22, 0x41}, /* 'K' */
    {0x7F, 0x40, 0x40, 0x40, 0x40}, /* 'L' */
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, /* 'M' */
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, /* 'N' */
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, /* 'O' */
    {0x7F, 0x09, 0x09, 0x09, 0x06}, /* 'P' */
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, /* 'Q' */
    {0x7F, 0x09, 0x19, 0x29, 0x46}, /* 'R' */
    {0x46, 0x49, 0x49, 0x49, 0x31}, /* 'S' */
    {0x01, 0x01, 0x7F, 0x01, 0x01}, /* 'T' */
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, /* 'U' */
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, /* 'V' */
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, /* 'W' */
    {0x63, 0x14, 0x08, 0x14, 0x63}, /* 'X' */
    {0x07, 0x08, 0x70, 0x08, 0x07}, /* 'Y' */
    {0x61, 0x51, 0x49, 0x45, 0x43}, /* 'Z' */
    {0x00, 0x7F, 0x41, 0x41, 0x00}, /* '[' */
    {0x02, 0x04, 0x08, 0x10, 0x20}, /* '\\' */
    {0x00, 0x41, 0x41, 0x7F, 0x00}, /* ']' */
    {0x04, 0x02, 0x01, 0x02, 0x04}, /* '^' */
    {0x40, 0x40, 0x40, 0x40, 0x40}  /* '_' */
};
static const uint8_t UI_CUSTOM_RO glyph_x_lower[5] = {0x44, 0x28, 0x10, 0x28, 0x44}; /* 'x' (2x, 4x12) */
static const uint8_t UI_CUSTOM_RO glyph_pipe[5]    = {0x00, 0x00, 0x7F, 0x00, 0x00}; /* '|' */

/* ---- 14x14 1-bit block icons (MSB bit 13 = column 0, bit 0 = column 13) ----------------------- */
static const uint16_t UI_CUSTOM_RO icons14[UI_CICON_COUNT][14] = {
    /* GAT */
    {0x0000, 0x00C0, 0x00C0, 0x03F0, 0x04C8, 0x08C4, 0x1F3E, 0x08C4, 0x04C8, 0x03F0, 0x00C0, 0x00C0, 0x0000, 0x0000},
    /* OD */
    {0x0000, 0x07F8, 0x0804, 0x0B34, 0x0804, 0x0FFC, 0x0804, 0x09E4, 0x09E4, 0x0804, 0x07F8, 0x0000, 0x0000, 0x0000},
    /* NAM */
    {0x0000, 0x1FFE, 0x1002, 0x173A, 0x152A, 0x173A, 0x1002, 0x1FFE, 0x16DA, 0x1002, 0x1FFE, 0x0C0C, 0x0000, 0x0000},
    /* CAB */
    {0x0000, 0x0FFC, 0x0804, 0x0BF4, 0x0A14, 0x0AD4, 0x0AD4, 0x0A14, 0x0BF4, 0x0804, 0x0FFC, 0x0618, 0x0000, 0x0000},
    /* EQ */
    {0x0000, 0x0888, 0x0888, 0x1C88, 0x089C, 0x0888, 0x09C8, 0x0888, 0x0888, 0x0888, 0x0000, 0x0000, 0x0000, 0x0000},
    /* MOD */
    {0x0000, 0x0000, 0x0700, 0x0880, 0x1040, 0x2022, 0x0014, 0x000C, 0x0000, 0x0700, 0x0880, 0x1042, 0x003C, 0x0000},
    /* DLY */
    {0x0000, 0x0300, 0x0480, 0x0848, 0x0844, 0x0852, 0x0852, 0x0844, 0x0848, 0x0480, 0x0300, 0x0000, 0x0000, 0x0000},
    /* RVB */
    {0x0000, 0x01E0, 0x0618, 0x09E4, 0x1212, 0x14C9, 0x1529, 0x14C9, 0x1212, 0x09E4, 0x0618, 0x01E0, 0x0000, 0x0000},
    /* WAH */
    {0x0000, 0x0000, 0x001C, 0x0074, 0x01C8, 0x0710, 0x1C20, 0x1040, 0x1FFE, 0x0804, 0x0FFC, 0x0000, 0x0000, 0x0000},
    /* SPL */
    {0x0000, 0x0000, 0x007E, 0x00C0, 0x0180, 0x0300, 0x1E00, 0x1E00, 0x0300, 0x0180, 0x00C0, 0x007E, 0x0000, 0x0000}
};

/* ---- 8x8 1-bit status icons (MSB bit 7 = column 0, bit 0 = column 7) --------------------------- */
const uint8_t UI_CUSTOM_RO icon8_bt[8]   = {0x10, 0x18, 0x54, 0x38, 0x38, 0x54, 0x18, 0x10};
const uint8_t UI_CUSTOM_RO icon8_usb[8]  = {0x10, 0x38, 0x12, 0x52, 0x56, 0x30, 0x10, 0x38};
const uint8_t UI_CUSTOM_RO icon8_bat[8]  = {0x00, 0x7E, 0x43, 0x7B, 0x7B, 0x43, 0x7E, 0x00};
static const uint16_t UI_CUSTOM_RO ic12_usb[12] = {
    0x020, 0x070, 0x020, 0x124, 0x124, 0x0A8, 0x070, 0x020, 0x070, 0x070, 0x020, 0x000
};
static const uint16_t UI_CUSTOM_RO ic12_bt[12] = {
    0x020, 0x030, 0x028, 0x124, 0x0A8, 0x070, 0x0A8, 0x124, 0x028, 0x030, 0x020, 0x000
};

/* ---- Off-screen RGB565 backbuffer in SDRAM (supports in-place integer dimming) ----------------- */
static uint16_t custom_fb[UI_CUSTOM_W * UI_CUSTOM_H] UI_CUSTOM_SDRAM;
static uint32_t band_sums[UI_CUSTOM_H / LCD_BAND] UI_CUSTOM_OCRAM;

/* ---- Tiny freestanding string & number helpers ------------------------------------------------- */
UI_CUSTOM_FN int c_strlen(const char *s)
{
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

UI_CUSTOM_FN char *c_put(char *o, const char *s)
{
    if (s) {
        while (*s) *o++ = *s++;
    }
    *o = '\0';
    return o;
}

UI_CUSTOM_FN char *c_put_u(char *o, uint32_t v)
{
    char tmp[11];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v);
    while (n) *o++ = tmp[--n];
    *o = '\0';
    return o;
}

UI_CUSTOM_FN char *c_put_pad2(char *o, uint32_t v)
{
    if (v >= 100u) *o++ = (char)('0' + ((v / 100u) % 10u));
    *o++ = (char)('0' + ((v / 10u) % 10u));
    *o++ = (char)('0' + (v % 10u));
    *o = '\0';
    return o;
}

/* ---- Crisp RGB565 framebuffer primitives ------------------------------------------------------- */
UI_CUSTOM_FN void fb_px(uint16_t *fb, int x, int y, uint16_t c)
{
    if ((unsigned)x < UI_CUSTOM_W && (unsigned)y < UI_CUSTOM_H)
        fb[y * UI_CUSTOM_W + x] = c;
}

UI_CUSTOM_COLD void fb_fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
    int x1 = x < 0 ? 0 : x;
    int y1 = y < 0 ? 0 : y;
    int x2 = x + w > UI_CUSTOM_W ? UI_CUSTOM_W : x + w;
    int y2 = y + h > UI_CUSTOM_H ? UI_CUSTOM_H : y + h;
    if (x1 >= x2 || y1 >= y2) return;
    for (int py = y1; py < y2; py++) {
        uint16_t *row = fb + py * UI_CUSTOM_W;
        for (int px = x1; px < x2; px++)
            row[px] = c;
    }
}

UI_CUSTOM_FN void fb_hline(uint16_t *fb, int x, int y, int w, uint16_t c)
{
    fb_fill_rect(fb, x, y, w, 1, c);
}

UI_CUSTOM_FN void fb_vline(uint16_t *fb, int x, int y, int h, uint16_t c)
{
    fb_fill_rect(fb, x, y, 1, h, c);
}

/* Exact pixel-for-pixel mirror of fillRoundRect / drawRoundRect from the user's HTML simulator */
UI_CUSTOM_COLD void fb_fill_rrect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c)
{
    if (w <= 0 || h <= 0) return;
    if (cur_style == UI_CSTYLE_BRUTAL) r = 0;
    else if (cur_style == UI_CSTYLE_GHIBLI && r > 0 && r < 4 && w >= 12 && h >= 12) r = 4;
    else if (cur_style == UI_CSTYLE_STOCK && r > 0 && r < 6 && w >= 16 && h >= 16) r = 6;
    else if (cur_style == UI_CSTYLE_SOFT && r > 0 && r < 8 && w >= 20 && h >= 18) r = 8;
    else if (cur_style == UI_CSTYLE_GLASS && r > 0 && r < 8 && w >= 20 && h >= 18) r = 8;
    int m = (w < h ? w : h) / 2;
    if (r > m) r = m;
    if (r <= 0) {
        fb_fill_rect(fb, x, y, w, h, c);
        return;
    }
    fb_fill_rect(fb, x + r, y, w - 2 * r, h, c);
    fb_fill_rect(fb, x, y + r, r, h - 2 * r, c);
    fb_fill_rect(fb, x + w - r, y + r, r, h - 2 * r, c);
    for (int dy = 0; dy < r; dy++) {
        for (int dx = 0; dx < r; dx++) {
            if ((r - 1 - dx) * (r - 1 - dx) + (r - 1 - dy) * (r - 1 - dy) <= r * r - r) {
                fb_px(fb, x + dx, y + dy, c);
                fb_px(fb, x + w - 1 - dx, y + dy, c);
                fb_px(fb, x + dx, y + h - 1 - dy, c);
                fb_px(fb, x + w - 1 - dx, y + h - 1 - dy, c);
            }
        }
    }
}

UI_CUSTOM_COLD void fb_draw_rrect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c, int thick)
{
    if (w <= 0 || h <= 0 || thick <= 0) return;
    if (cur_style == UI_CSTYLE_BRUTAL) r = 0;
    else if (cur_style == UI_CSTYLE_GHIBLI && r > 0 && r < 4 && w >= 12 && h >= 12) r = 4;
    else if (cur_style == UI_CSTYLE_STOCK && r > 0 && r < 6 && w >= 16 && h >= 16) r = 6;
    else if (cur_style == UI_CSTYLE_SOFT && r > 0 && r < 8 && w >= 20 && h >= 18) r = 8;
    else if (cur_style == UI_CSTYLE_GLASS && r > 0 && r < 8 && w >= 20 && h >= 18) r = 8;
    for (int t = 0; t < thick; t++) {
        int tx = x + t, ty = y + t, tw = w - 2 * t, th = h - 2 * t;
        int tr = r - t;
        if (tr < 0) tr = 0;
        if (tw <= 0 || th <= 0) break;
        int m = (tw < th ? tw : th) / 2;
        if (tr > m) tr = m;
        fb_hline(fb, tx + tr, ty, tw - 2 * tr, c);
        fb_hline(fb, tx + tr, ty + th - 1, tw - 2 * tr, c);
        fb_vline(fb, tx, ty + tr, th - 2 * tr, c);
        fb_vline(fb, tx + tw - 1, ty + tr, th - 2 * tr, c);
        if (tr > 0) {
            if (cur_style == UI_CSTYLE_AEON) {
                /* AEON signature: crisp 1px beveled/cut retro-futuristic corner (52b94ef) */
                fb_px(fb, tx + 1, ty + 1, c);
                fb_px(fb, tx + tw - 2, ty + 1, c);
                fb_px(fb, tx + 1, ty + th - 2, c);
                fb_px(fb, tx + tw - 2, ty + th - 2, c);
            } else {
                int lim = tr * tr - tr;
                for (int dy = 0; dy < tr; dy++) {
                    int oy = tr - 1 - dy;
                    for (int dx = 0; dx < tr; dx++) {
                        int ox = tr - 1 - dx;
                        if (ox * ox + oy * oy <= lim) {
                            bool out_l = (dx == 0) || ((ox + 1) * (ox + 1) + oy * oy > lim);
                            bool out_u = (dy == 0) || (ox * ox + (oy + 1) * (oy + 1) > lim);
                            if (out_l || out_u) {
                                fb_px(fb, tx + dx, ty + dy, c);
                                fb_px(fb, tx + tw - 1 - dx, ty + dy, c);
                                fb_px(fb, tx + dx, ty + th - 1 - dy, c);
                                fb_px(fb, tx + tw - 1 - dx, ty + th - 1 - dy, c);
                            }
                        }
                    }
                }
            }
        }
    }
}

UI_CUSTOM_COLD void fb_card_box(uint16_t *fb, int x, int y, int w, int h, int r,
                                uint16_t fill, uint16_t edge, int thick)
{
    uint8_t st = cur_style;
    if (st == UI_CSTYLE_GLASS) {
        int gr = (r > 0 && r < 8 && w >= 22 && h >= 18) ? 8 : r;
        fb_glass_panel(fb, x, y, w, h, gr, fill, (thick >= 2) ? 148 : 112, true, thick >= 2, edge);
        return;
    }
    if (st == UI_CSTYLE_BRUTAL) {
        fb_fill_rect(fb, x, y, w, h, fill);
        fb_draw_rrect(fb, x, y, w, h, 0, edge, thick);
        return;
    }
    if (st == UI_CSTYLE_STOCK || st == UI_CSTYLE_SOFT) {
        int sr = (st == UI_CSTYLE_SOFT && r > 0 && r < 8 && w >= 22 && h >= 18) ? 8 : r;
        fb_rbox_aa(fb, x, y, w, h, sr, fill);
        if (thick >= 2) fb_draw_rrect(fb, x, y, w, h, sr, edge, thick);
        return;
    }
    if (st == UI_CSTYLE_GHIBLI && w >= 8 && h >= 8) {
        uint16_t sh = UI_RGB565(0x0D, 0x0C, 0x14);
        int sr = (r > 0 && r < 4 && w >= 12 && h >= 12) ? 4 : r;
        fb_fill_rrect(fb, x + 2, y + 2, w, h, sr, sh);
    }
    fb_fill_rrect(fb, x, y, w, h, r, fill);
    fb_draw_rrect(fb, x, y, w, h, r, edge, thick);
}

UI_CUSTOM_FN static const uint8_t *glyph5x7(char ch)
{
    if (ch == 'x') return glyph_x_lower;
    if (ch == '|') return glyph_pipe;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - ('a' - 'A'));
    if (ch >= 0x20 && ch <= 0x5F) return font5x7[(int)(ch - 0x20)];
    return font5x7[0];
}

UI_CUSTOM_COLD static void fb_draw_char(uint16_t *fb, int x, int y, char ch, uint16_t c, int scale)
{
    const uint8_t *g = glyph5x7(ch);
    for (int col = 0; col < 5; col++) {
        uint8_t bits = g[col];
        if (!bits) continue;
        for (int row = 0; row < 7; row++) {
            if (bits & (1u << row)) {
                if (scale == 1)
                    fb_px(fb, x + col, y + row, c);
                else
                    fb_fill_rect(fb, x + col * scale, y + row * scale, scale, scale, c);
            }
        }
    }
}

UI_CUSTOM_COLD void fb_draw_text_max(uint16_t *fb, int x, int y, const char *s, uint16_t c, int scale, int max_px)
{
    if (!s) return;
    int cx = x;
    int gw = 5 * scale;
    for (int i = 0; s[i]; i++) {
        if (max_px > 0 && (cx - x + gw) > max_px) break;
        fb_draw_char(fb, cx, y, s[i], c, scale);
        cx += 6 * scale;
    }
}

UI_CUSTOM_COLD void fb_draw_text(uint16_t *fb, int x, int y, const char *s, uint16_t c, int scale)
{
    fb_draw_text_max(fb, x, y, s, c, scale, 0);
}

UI_CUSTOM_COLD int fb_measure_text(const char *s, int scale)
{
    int n = c_strlen(s);
    return n > 0 ? (n * 6 * scale - scale) : 0;
}

UI_CUSTOM_COLD void fb_draw_text_centered(uint16_t *fb, int cx, int y, const char *s, uint16_t c, int scale)
{
    int tw = fb_measure_text(s, scale);
    fb_draw_text(fb, cx - tw / 2, y, s, c, scale);
}

UI_CUSTOM_COLD void fb_draw_aa_max(uint16_t *fb, int x, int y, const char *s,
                                   uint16_t fg, const struct lcd_font *f, int max_px)
{
    if (!s || !f) return;
    int pen = x;
    int fr = (fg >> 11) & 31, fgc = (fg >> 5) & 63, fb_c = fg & 31;
    for (; *s; s++) {
        char ch = *s;
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        const struct lcd_glyph *g = &f->g[ch - 0x20];
        if (max_px > 0 && (pen - x + (int)g->adv) > max_px) break;
        if (!f->rle && g->w > 0 && g->h > 0) {
            int stride = ((int)g->w + 1) >> 1;
            const uint8_t *px_base = f->px + g->off;
            for (int gy = 0; gy < (int)g->h; gy++) {
                int py = y + (int)g->y0 + gy;
                if ((unsigned)py >= (unsigned)UI_CUSTOM_H) continue;
                const uint8_t *src = px_base + gy * stride;
                uint16_t *row = fb + py * UI_CUSTOM_W;
                for (int gx = 0; gx < (int)g->w; gx++) {
                    int px = pen + (int)g->x0 + gx;
                    if ((unsigned)px >= (unsigned)UI_CUSTOM_W) continue;
                    int a = (src[gx >> 1] >> ((gx & 1) * 4)) & 15;
                    if (!a) continue;
                    if (a == 15) {
                        row[px] = fg;
                    } else {
                        uint16_t bg = row[px];
                        int br = (bg >> 11) & 31, bgc = (bg >> 5) & 63, bb = bg & 31;
                        int r = br + (fr - br) * a / 15;
                        int g_c = bgc + (fgc - bgc) * a / 15;
                        int b = bb + (fb_c - bb) * a / 15;
                        row[px] = (uint16_t)((r << 11) | (g_c << 5) | b);
                    }
                }
            }
        }
        pen += (int)g->adv;
    }
}

UI_CUSTOM_COLD void fb_draw_aa(uint16_t *fb, int x, int y, const char *s,
                               uint16_t fg, const struct lcd_font *f)
{
    fb_draw_aa_max(fb, x, y, s, fg, f, 0);
}

UI_CUSTOM_COLD int fb_measure_aa(const char *s, const struct lcd_font *f)
{
    if (!s || !f) return 0;
    return lcd_text_width(s, f);
}

UI_CUSTOM_COLD void fb_draw_aa_centered(uint16_t *fb, int cx, int y, const char *s,
                                        uint16_t fg, const struct lcd_font *f)
{
    int tw = fb_measure_aa(s, f);
    fb_draw_aa_max(fb, cx - tw / 2, y, s, fg, f, 0);
}

UI_CUSTOM_COLD int fb_aa_vcenter_y(int by, int bh, const struct lcd_font *f)
{
    if (!f) return by;
    const struct lcd_glyph *cap = &f->g['H' - 0x20];
    return by + (bh - (int)cap->h) / 2 - (int)cap->y0;
}

UI_CUSTOM_COLD void fb_draw_battery_big(uint16_t *fb, int x, int y, int8_t pct, bool chg,
                                        const ui_custom_theme_t *t)
{
    uint16_t col = chg ? t->amber
                 : (pct >= 0 && pct <= 15) ? t->red
                 : (pct < 0) ? t->muted : t->green;
    fb_draw_rrect(fb, x, y, 18, 11, 2, col, 1);
    fb_fill_rect(fb, x + 18, y + 3, 2, 5, col);
    if (pct >= 0) {
        int p = pct > 100 ? 100 : (int)pct;
        int fw = (14 * p + 50) / 100;
        if (p > 0 && fw < 1) fw = 1;
        if (fw > 0) fb_fill_rect(fb, x + 2, y + 2, fw, 7, col);
    } else {
        fb_fill_rect(fb, x + 5, y + 4, 8, 3, t->dim);
    }
    if (chg) {
        uint16_t bolt = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
        fb_fill_rect(fb, x + 8, y + 2, 3, 3, bolt);
        fb_fill_rect(fb, x + 7, y + 5, 5, 1, bolt);
        fb_fill_rect(fb, x + 9, y + 6, 3, 3, bolt);
    }
}

UI_CUSTOM_COLD void fb_draw_icon8(uint16_t *fb, int x, int y, const uint8_t rows[8], uint16_t c)
{
    for (int r = 0; r < 8; r++) {
        uint8_t bits = rows[r];
        for (int col = 0; col < 8; col++) {
            if (bits & (0x80u >> col))
                fb_px(fb, x + col, y + r, c);
        }
    }
}

UI_CUSTOM_COLD void fb_draw_icon14(uint16_t *fb, int x, int y, uint8_t icon_id, uint16_t c)
{
    if (icon_id >= UI_CICON_COUNT) icon_id = UI_CICON_OD;
    const uint16_t *rows = icons14[icon_id];
    for (int r = 0; r < 14; r++) {
        uint16_t bits = rows[r];
        for (int col = 0; col < 14; col++) {
            if (bits & (0x2000u >> col))
                fb_px(fb, x + col, y + r, c);
        }
    }
}

UI_CUSTOM_FN void fb_scanlines(uint16_t *fb)
{
    for (int y = 1; y < UI_CUSTOM_H; y += 2) {
        uint16_t *row = fb + y * UI_CUSTOM_W;
        for (int x = 0; x < UI_CUSTOM_W; x++) {
            uint16_t c = row[x];
            row[x] = (uint16_t)(c - ((c >> 3) & 0x18E3u));
        }
    }
}

/* Pure integer RGB565 dimming adapted for both Dark and Light themes */
UI_CUSTOM_FN void fb_dim_screen(uint16_t *fb, bool is_light)
{
    const uint16_t slate = UI_RGB565(0x1E, 0x29, 0x3B);
    if (cur_style == UI_CSTYLE_GHIBLI) {
        for (int y = 0; y < UI_CUSTOM_H; y++) {
            uint16_t *row = fb + y * UI_CUSTOM_W;
            for (int x = 0; x < UI_CUSTOM_W; x++) {
                if (((x + y) & 1) == 0) row[x] = is_light ? slate : 0u;
            }
        }
        return;
    }
    const uint32_t s = ((uint32_t)slate | ((uint32_t)slate << 16)) & 0x07E0F81Fu;
    for (int i = 0; i < UI_CUSTOM_W * UI_CUSTOM_H; i++) {
        uint16_t c = fb[i];
        if (is_light) {
            uint32_t d = ((uint32_t)c | ((uint32_t)c << 16)) & 0x07E0F81Fu;
            uint32_t r = ((d * 17u + s * 15u) >> 5) & 0x07E0F81Fu;
            fb[i] = (uint16_t)(r | (r >> 16));
        } else {
            fb[i] = (uint16_t)(((c >> 2) & 0x39E7u) + ((c >> 3) & 0x18E3u));
        }
    }
}

UI_CUSTOM_FN uint16_t dsp_load_color(uint8_t load, const ui_custom_theme_t *t)
{
    if (load >= 90u) return t->red;
    if (load >= 75u) return t->amber;
    return t->green;
}

static void fb_glass_backdrop(uint16_t *fb, const ui_custom_theme_t *t);
static void draw_top_status_right(uint16_t *fb, const ui_custom_home_state_t *st,
                                  const ui_custom_theme_t *t, uint16_t ink_on_acc, bool aa_bat);

UI_CUSTOM_COLD void ui_style_backdrop(uint16_t *fb, const ui_custom_theme_t *t)
{
    if (cur_style == UI_CSTYLE_GLASS)
        fb_glass_backdrop(fb, t);
    else
        fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);
}

UI_CUSTOM_FN void draw_top_bar_frame(uint16_t *fb, const ui_custom_theme_t *t)
{
    if (cur_style == UI_CSTYLE_SOFT) {
        fb_rbox_aa(fb, 6, 4, UI_CUSTOM_W - 12, 23, 10, t->surface);
        return;
    }
    if (cur_style == UI_CSTYLE_GLASS) {
        fb_glass_panel(fb, 6, 4, UI_CUSTOM_W - 12, 23, 11,
                       blend565(t->surface, t->text, 18), 140, true, false, t->accent);
        return;
    }
    if (cur_style != UI_CSTYLE_STOCK) {
        fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, 30, t->surface);
        fb_hline(fb, 0, 29, UI_CUSTOM_W, t->border);
    }
    if (cur_style == UI_CSTYLE_GHIBLI && !t->is_light)
        fb_hline(fb, 0, 30, UI_CUSTOM_W, UI_RGB565(0x0D, 0x0C, 0x14));
}

UI_CUSTOM_COLD void draw_bottom_hint(uint16_t *fb, const ui_custom_theme_t *t, const char *txt)
{
    int by = 217, bh = 23;
    if (cur_style == UI_CSTYLE_SOFT) {
        by = 217; bh = 19;
        fb_rbox_aa(fb, 6, by, UI_CUSTOM_W - 12, bh, 9, t->surface);
    } else if (cur_style == UI_CSTYLE_GLASS) {
        by = 217; bh = 19;
        fb_glass_panel(fb, 6, by, UI_CUSTOM_W - 12, bh, 9,
                       blend565(t->surface, t->text, 18), 130, true, false, t->accent);
    } else {
        fb_fill_rect(fb, 0, by, UI_CUSTOM_W, bh, t->surface);
        if (cur_style != UI_CSTYLE_STOCK)
            fb_hline(fb, 0, by, UI_CUSTOM_W, t->border);
    }
    if (fb_measure_aa(txt, &font_small) <= UI_CUSTOM_W - 16)
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(by, bh, &font_small), txt, t->muted, &font_small);
    else
        fb_draw_text_centered(fb, UI_CUSTOM_W / 2, by + (bh - 7) / 2, txt, t->muted, 1);
}

UI_CUSTOM_FN int draw_dsp_text(uint16_t *fb, int x, uint8_t load, const ui_custom_theme_t *t, bool center)
{
    char buf[8];
    uint16_t dc = dsp_load_color(load, t);
    char *o = c_put_u(buf, load);
    c_put(o, "%");
    int dw = fb_measure_aa("DSP ", &font_small);
    int pw = fb_measure_aa(buf, &font_small);
    int dx = center ? (UI_CUSTOM_W - (dw + pw)) / 2 : x;
    int dy = fb_aa_vcenter_y(0, 29, &font_small);
    fb_draw_aa(fb, dx, dy, "DSP ", t->muted, &font_small);
    fb_draw_aa(fb, dx + dw, dy, buf, dc, &font_small);
    return dx + dw + pw;
}

UI_CUSTOM_COLD static const ui_custom_theme_t *stock_auto_theme(void)
{
    static ui_custom_theme_t palette;
    const struct ui_theme *t = ui_theme_now();
    palette = (ui_custom_theme_t){
        t->name, false, false,
        t->bg, t->panel, t->sel, t->off,
        t->accent, UI_RGB565(255, 214, 64), t->track,
        t->text, t->dim, t->off,
        UI_RGB565(80, 200, 120), UI_RGB565(255, 70, 60)
    };
    return &palette;
}

UI_CUSTOM_COLD const ui_custom_theme_t *ui_custom_get_theme(uint8_t idx)
{
    if (idx == UI_CTHEME_STOCK_AUTO) return stock_auto_theme();
    if (idx >= UI_CTHEME_COUNT) idx = UI_CTHEME_OBSIDIAN_CYAN;
    return &custom_themes[idx];
}

/* ---- Screen 1: Performance Home (320x240) ------------------------------------------------------ */
UI_CUSTOM_FN static void draw_fs_card(uint16_t *fb, int x, int y, int w, int h, const char *tag,
                         const ui_custom_fs_card_t *fs, const ui_custom_theme_t *t)
{
    bool gh = (cur_style == UI_CSTYLE_GHIBLI);
    fb_card_box(fb, x, y, w, h, gh ? 2 : 5, t->surface, t->border, 1);
    /* Discrete vertical LED pip on left (replaces high-contrast full-width bar) */
    fb_fill_rect(fb, x + 5, y + (h - 10) / 2, 3, 10, fs->led_color);
    if (gh) fb_px(fb, x + 5, y + (h - 10) / 2, t->text);

    int ty_aa = fb_aa_vcenter_y(y, h, &font_small);
    int ty_px = y + (h - 7) / 2;
    fb_draw_text(fb, x + 12, ty_px, tag, t->dim, 1);

    /* Right-aligned subtle mode tag */
    char mshort[8];
    int mi = 0;
    while (fs->mode[mi] && mi < 5) { mshort[mi] = fs->mode[mi]; mi++; }
    mshort[mi] = '\0';
    int mw = fb_measure_text(mshort, 1);
    fb_draw_text(fb, x + w - mw - 6, ty_px, mshort, fs->led_color, 1);

    /* Center-left action label */
    int lx = x + 35;
    int lmax = (x + w - mw - 10) - lx;
    if (lmax > 8) {
        if (fb_measure_aa(fs->label, &font_small) <= lmax)
            fb_draw_aa_max(fb, lx, ty_aa, fs->label, t->text, &font_small, lmax);
        else
            fb_draw_text_max(fb, lx, ty_px, fs->label, t->text, 1, lmax);
    }
}

UI_CUSTOM_COLD static void draw_dashed_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
    for (int dx = 0; dx < w; dx += 4) {
        fb_fill_rect(fb, x + dx, y, 2, 1, c);
        fb_fill_rect(fb, x + dx, y + h - 1, 2, 1, c);
    }
    for (int dy = 0; dy < h; dy += 4) {
        fb_fill_rect(fb, x, y + dy, 1, 2, c);
        fb_fill_rect(fb, x + w - 1, y + dy, 1, 2, c);
    }
}

UI_CUSTOM_COLD static void draw_perf_chain_block(uint16_t *fb, int x, int y, int w, int h,
                                                  const ui_custom_block_t *b, bool act,
                                                  const ui_custom_theme_t *t, uint16_t ink_on_acc,
                                                  uint16_t glass_tint, bool is_split)
{
    uint8_t st = cur_style;
    if (st == UI_CSTYLE_STOCK) {
        int r = h / 4;
        if (act) fb_rbox_aa(fb, x, y, w, h, r, b->color);
        else fb_rframe_aa(fb, x, y, w, h, r, 1, t->dim, t->bg);
        return;
    }
    uint16_t lc = act ? t->text : t->dim;
    int ty = y, th = h;
    if (st == UI_CSTYLE_BRUTAL) {
        if (act) {
            fb_fill_rect(fb, x, y, w, h, b->color);
            fb_fill_rect(fb, x + 2, y + 2, 3, 3, ink_on_acc);
            lc = ink_on_acc; ty = y + 2; th = h - 2;
        } else {
            fb_fill_rect(fb, x, y, w, h, t->bg);
            draw_dashed_rect(fb, x, y, w, h, t->dim);
        }
    } else if (st == UI_CSTYLE_SOFT) {
        int r = is_split ? (h >= 18 ? 7 : 5) : 10;
        fb_rbox_aa(fb, x, y, w, h, r, act ? b->bg : t->surface);
        int led_y = is_split ? 2 : 4;
        if (act) {
            fb_rbox_aa(fb, x + w / 2 - 5, y + led_y, 10, 3, 1, b->color);
            ty = y + led_y + 3; th = h - (led_y + 3);
        }
    } else if (st == UI_CSTYLE_GLASS) {
        int r = is_split ? (h >= 18 ? 7 : 5) : 10;
        fb_glass_panel(fb, x, y, w, h, r, act ? b->color : glass_tint, act ? 150 : 44, true, false, act ? b->color : t->dim);
        lc = act ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->dim;
    } else if (st == UI_CSTYLE_GHIBLI) {
        if (act) {
            fb_card_box(fb, x, y, w, h, 2, b->color, t->bg, 1);
            fb_fill_rect(fb, x + w / 2 - 2, y + 2, 4, 2, t->text);
            lc = ink_on_acc; ty = y + 2; th = h - 2;
        } else {
            fb_card_box(fb, x, y, w, h, 2, t->surface, t->dim, 1);
            for (int dy = 2; dy < h - 2; dy++)
                for (int dx = 2; dx < w - 2; dx++)
                    if (((dx >> 1) + (dy >> 1)) & 1) fb_px(fb, x + dx, y + dy, t->surface2);
        }
    } else {
        /* AEON */
        fb_card_box(fb, x, y, w, h, 3, act ? b->bg : t->surface, act ? b->color : t->dim, 1);
    }
    if (fb_measure_aa(b->id, &font_small) <= w - 4)
        fb_draw_aa_centered(fb, x + w / 2, fb_aa_vcenter_y(ty, th, &font_small), b->id, lc, &font_small);
    else
        fb_draw_text_centered(fb, x + w / 2, ty + (th - 7) / 2, b->id, lc, 1);
}

static void draw_chain_wire_h(uint16_t *fb, int x, int y, int w, uint16_t c)
{
    if (w <= 0) return;
    uint8_t st = cur_style;
    if (st == UI_CSTYLE_GLASS) {
        uint16_t white = UI_RGB565(0xFF, 0xFF, 0xFF);
        uint16_t *row = fb + y * UI_CUSTOM_W;
        for (int i = 0; i < w; i++)
            if (x + i >= 0 && x + i < UI_CUSTOM_W) row[x + i] = blend565(row[x + i], white, 72);
    } else if (st == UI_CSTYLE_SOFT) {
        fb_fill_rect(fb, x, y - 1, w, 3, c);
    } else if (st == UI_CSTYLE_STOCK) {
        fb_fill_rect(fb, x, y - 1, w, 2, c);
    } else {
        fb_hline(fb, x, y, w, c);
    }
}

static void draw_chain_wire_v(uint16_t *fb, int x, int y, int h, uint16_t c)
{
    if (h <= 0) return;
    uint8_t st = cur_style;
    if (st == UI_CSTYLE_GLASS) {
        uint16_t white = UI_RGB565(0xFF, 0xFF, 0xFF);
        for (int i = 0; i < h; i++)
            if (y + i >= 0 && y + i < UI_CUSTOM_H) {
                uint16_t *p = &fb[(y + i) * UI_CUSTOM_W + x];
                *p = blend565(*p, white, 72);
            }
    } else if (st == UI_CSTYLE_SOFT) {
        fb_fill_rect(fb, x - 1, y, 3, h, c);
    } else if (st == UI_CSTYLE_STOCK) {
        fb_fill_rect(fb, x, y, 2, h, c);
    } else {
        fb_vline(fb, x, y, h, c);
    }
}

static void draw_split_row(uint16_t *fb, const ui_custom_home_state_t *st, const int *idxs, int cnt,
                           int x, int y_mid, int pw, int ph, int pg, uint16_t wc,
                           bool gate_split, const ui_custom_theme_t *t, uint16_t ink_on_acc, uint16_t glass_tint)
{
    for (int i = 0; i < cnt; i++) {
        const ui_custom_block_t *b = &st->blocks[idxs[i]];
        bool act = gate_split ? (b->active && st->split_active) : b->active;
        draw_perf_chain_block(fb, x, y_mid - ph / 2, pw, ph, b, act, t, ink_on_acc, glass_tint, true);
        if (i + 1 < cnt) draw_chain_wire_h(fb, x + pw, y_mid, pg, wc);
        x += pw + pg;
    }
}

__attribute__((noinline)) static void draw_perf_split_strip(uint16_t *fb, const ui_custom_home_state_t *st,
                                                            const ui_custom_theme_t *t, uint16_t ink_on_acc)
{
    int pre[UI_CUSTOM_MAX_BLOCKS], ra[UI_CUSTOM_MAX_BLOCKS], rb[UI_CUSTOM_MAX_BLOCKS], post[UI_CUSTOM_MAX_BLOCKS];
    int npre = 0, na = 0, nb = 0, npost = 0;
    for (int i = 0; i < st->block_count && i < UI_CUSTOM_MAX_BLOCKS; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        if (b->lane == 1u) ra[na++] = i;
        else if (b->lane == 2u) rb[nb++] = i;
        else if (b->is_post) post[npost++] = i;
        else pre[npre++] = i;
    }
    uint8_t sty = cur_style;
    uint16_t glass_tint = blend565(t->surface, t->text, 18);
    int npar = na > nb ? na : (nb > 0 ? nb : 1);
    int units = npre + npar + npost;
    int gaps = (npre > 1 ? npre - 1 : 0) + (npar > 1 ? npar - 1 : 0) + (npost > 1 ? npost - 1 : 0);
    int fork = 18 + (npre > 0 ? 4 : 0) + (npost > 0 ? 4 : 0);
    int max_w = (sty == UI_CSTYLE_STOCK) ? 264 : (sty == UI_CSTYLE_GLASS ? 280 : 296);
    int pw = (sty == UI_CSTYLE_STOCK) ? 14 : (sty == UI_CSTYLE_SOFT ? 34 : (sty == UI_CSTYLE_GLASS ? 34 : 32));
    int ph = (sty == UI_CSTYLE_STOCK) ? 16 : (sty == UI_CSTYLE_SOFT ? 20 : (sty == UI_CSTYLE_GLASS ? 18 : 20));
    int pg = (sty == UI_CSTYLE_STOCK) ? 8 : 5;
    int min_pw = (sty == UI_CSTYLE_STOCK) ? 10 : 18;
    while (units * pw + gaps * pg + fork > max_w && pg > 2) pg--;
    while (units * pw + gaps * pg + fork > max_w && pw > min_pw) pw--;
    if (sty == UI_CSTYLE_STOCK) ph = pw;

    int total = units * pw + gaps * pg + fork;
    int x = ((sty == UI_CSTYLE_STOCK) ? 148 : 160) - total / 2;
    int ym = (sty == UI_CSTYLE_STOCK) ? 179 : (sty == UI_CSTYLE_GLASS ? 170 : (sty == UI_CSTYLE_SOFT ? 168 : 164));
    int dy = (sty == UI_CSTYLE_STOCK) ? 3 + ph / 2 : (sty == UI_CSTYLE_GLASS ? 11 : 12);
    uint16_t lc = (sty == UI_CSTYLE_SOFT) ? t->surface2 : (sty == UI_CSTYLE_STOCK ? t->dim : t->border);
    uint16_t rc = st->split_active ? ((sty == UI_CSTYLE_SOFT) ? t->surface2 : t->muted) : lc;

    if (npre > 0) {
        draw_split_row(fb, st, pre, npre, x, ym, pw, ph, pg, lc, false, t, ink_on_acc, glass_tint);
        x += npre * pw + (npre - 1) * pg;
        draw_chain_wire_h(fb, x, ym, 4, lc);
        x += 4;
    }

    int xs = x, xr = xs + 9, xe = xr + npar * pw + (npar - 1) * pg, xm = xe + 9;
    draw_chain_wire_v(fb, xs, ym - dy, dy * 2 + 1, rc);
    draw_chain_wire_h(fb, xs, ym - dy, xr - xs, rc);
    draw_chain_wire_h(fb, xs, ym + dy, xr - xs, rc);
    draw_chain_wire_v(fb, xm, ym - dy, dy * 2 + 1, rc);

    int *lanes[2] = {ra, rb};
    int lcnt[2] = {na, nb};
    int ly[2] = {ym - dy, ym + dy};
    for (int l = 0; l < 2; l++) {
        if (lcnt[l] == 0) draw_chain_wire_h(fb, xr, ly[l], xe - xr, rc);
        else {
            draw_split_row(fb, st, lanes[l], lcnt[l], xr, ly[l], pw, ph, pg, rc, true, t, ink_on_acc, glass_tint);
            int end_x = xr + lcnt[l] * pw + (lcnt[l] - 1) * pg;
            if (end_x < xe) draw_chain_wire_h(fb, end_x, ly[l], xe - end_x, rc);
        }
        draw_chain_wire_h(fb, xe, ly[l], xm - xe, rc);
    }

    if (sty == UI_CSTYLE_STOCK && !st->split_active)
        draw_chain_wire_h(fb, xs, ym, xm - xs + 2, lc);
    if (npost > 0) {
        draw_chain_wire_h(fb, xm, ym, 4, lc);
        draw_split_row(fb, st, post, npost, xm + 4, ym, pw, ph, pg, lc, false, t, ink_on_acc, glass_tint);
    }
}

UI_CUSTOM_COLD static int draw_hero_line(uint16_t *fb, int nx, int y, int nw, const char *ln,
                                          uint16_t col, bool allow_scale4)
{
    if (cur_style == UI_CSTYLE_STOCK) {
        const struct lcd_font *f = (fb_measure_aa(ln, &font_title) <= nw) ? &font_title : &font_body;
        int w = fb_measure_aa(ln, f);
        fb_draw_aa_max(fb, nx, y - (f == &font_title ? 4 : 0), ln, col, f, nw);
        return nx + (w > nw ? nw : w);
    }
    int w4 = allow_scale4 ? fb_measure_text(ln, 4) : (nw + 1);
    int w3 = fb_measure_text(ln, 3);
    int w;
    if (w4 <= nw) {
        fb_draw_text_max(fb, nx, y, ln, col, 4, nw);
        w = w4;
    } else if (w3 <= nw) {
        fb_draw_text_max(fb, nx, y, ln, col, 3, nw);
        w = w3;
    } else if (fb_measure_aa(ln, &font_title) <= nw) {
        fb_draw_aa_max(fb, nx, y - 3, ln, col, &font_title, nw);
        w = fb_measure_aa(ln, &font_title);
    } else {
        fb_draw_text_max(fb, nx, y + 3, ln, col, 2, nw);
        w = fb_measure_text(ln, 2);
        if (w > nw) w = nw;
    }
    return nx + w;
}

__attribute__((noinline)) static void fb_draw_rle_aa(uint16_t *fb, int x, int y, const char *s,
                                                   uint16_t fg, const struct lcd_font *f, int max_px)
{
    if (!s || !f) return;
    if (!f->rle) { fb_draw_aa_max(fb, x, y, s, fg, f, max_px); return; }
    int pen = x;
    int fr = (fg >> 11) & 31, fgc = (fg >> 5) & 63, fb_c = fg & 31;
    const uint8_t *base = f->px;
    for (; *s; s++) {
        char ch = *s;
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        const struct lcd_glyph *g = &f->g[ch - 0x20];
        if (max_px > 0 && (pen - x + (int)g->adv) > max_px) break;
        const uint8_t *p = base + g->off;
        uint8_t n = 0, v = 0;
        for (int gy = 0; gy < (int)g->h; gy++) {
            int dy = y + (int)g->y0 + gy;
            for (int gx = 0; gx < (int)g->w; gx++) {
                if (!n) {
                    uint8_t b = *p++;
                    if (b < 0x80) { v = (b & 0x40) ? 15 : 0; n = (uint8_t)((b & 63) + 1); }
                    else { v = b & 15; n = 1; }
                }
                n--;
                if (!v || dy < 0 || dy >= UI_CUSTOM_H) continue;
                int dx = pen + (int)g->x0 + gx;
                if (dx < 0 || dx >= UI_CUSTOM_W) continue;
                uint16_t *dst = &fb[dy * UI_CUSTOM_W + dx];
                if (v >= 15) *dst = fg;
                else {
                    uint16_t bg = *dst;
                    int br = (bg >> 11) & 31, bgc = (bg >> 5) & 63, bb = bg & 31;
                    int r = br + (fr - br) * v / 15;
                    int gc = bgc + (fgc - bgc) * v / 15;
                    int bc = bb + (fb_c - bb) * v / 15;
                    *dst = (uint16_t)((r << 11) | (gc << 5) | bc);
                }
            }
        }
        pen += g->adv;
    }
}

__attribute__((noinline)) void fb_rbox_aa(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c)
{
    if (w <= 0 || h <= 0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    int fr = (c >> 11) & 31, fgc = (c >> 5) & 63, fb_c = c & 31;
    int R = 8 * r, R2 = R * R;
    for (int i = 0; i < h; i++) {
        int Y = y + i;
        if (Y < 0 || Y >= UI_CUSTOM_H) continue;
        int cy = (i < r) ? i : (i >= h - r ? h - 1 - i : -1);
        int k = 0;
        if (cy >= 0) {
            for (; k < r; k++) {
                int cv = 0;
                for (int sy = 0; sy < 4; sy++) {
                    int dy = R - (8 * cy + 2 * sy + 1);
                    int dy2 = dy * dy;
                    for (int sx = 0; sx < 4; sx++) {
                        int dx = R - (8 * k + 2 * sx + 1);
                        cv += (dx * dx + dy2 <= R2);
                    }
                }
                if (cv == 16) break;
                if (cv > 0) {
                    int lx = x + k, rx = x + w - 1 - k;
                    if (lx >= 0 && lx < UI_CUSTOM_W) {
                        uint16_t *p = &fb[Y * UI_CUSTOM_W + lx];
                        int br = (*p >> 11) & 31, bg = (*p >> 5) & 63, bb = *p & 31;
                        *p = (uint16_t)(((br + (fr - br) * cv / 16) << 11) |
                                        ((bg + (fgc - bg) * cv / 16) << 5) |
                                        (bb + (fb_c - bb) * cv / 16));
                    }
                    if (rx != lx && rx >= 0 && rx < UI_CUSTOM_W) {
                        uint16_t *p = &fb[Y * UI_CUSTOM_W + rx];
                        int br = (*p >> 11) & 31, bg = (*p >> 5) & 63, bb = *p & 31;
                        *p = (uint16_t)(((br + (fr - br) * cv / 16) << 11) |
                                        ((bg + (fgc - bg) * cv / 16) << 5) |
                                        (bb + (fb_c - bb) * cv / 16));
                    }
                }
            }
        }
        fb_hline(fb, x + k, Y, w - 2 * k, c);
    }
}

__attribute__((noinline)) void fb_rframe_aa(uint16_t *fb, int x, int y, int w, int h, int r, int t, uint16_t edge, uint16_t fill)
{
    fb_rbox_aa(fb, x, y, w, h, r, edge);
    fb_rbox_aa(fb, x + t, y + t, w - 2 * t, h - 2 * t, (r > t ? r - t : 0), fill);
}

UI_CUSTOM_COLD static void draw_perf_gear_btn(uint16_t *fb, int gx, int gy, bool gfoc, const ui_custom_theme_t *t)
{
    static const uint16_t ic14_g[14] = {
        0x0180, 0x0180, 0x13C8, 0x1FF8, 0x0E70, 0x0C30, 0x381C,
        0x381C, 0x0C30, 0x0E70, 0x1FF8, 0x13C8, 0x0180, 0x0180
    };
    int r = (cur_style == UI_CSTYLE_BRUTAL) ? 0
          : (cur_style == UI_CSTYLE_GHIBLI) ? 2
          : (cur_style == UI_CSTYLE_SOFT || cur_style == UI_CSTYLE_GLASS) ? 6 : 4;
    uint16_t gc = gfoc ? t->accent : t->muted;
    if (cur_style != UI_CSTYLE_STOCK)
        fb_card_box(fb, gx, gy, 20, 20, r, t->surface, gfoc ? t->accent : t->border, 1);
    for (int row = 0; row < 14; row++)
        for (int col = 0; col < 14; col++)
            if (ic14_g[row] & (1u << (13 - col))) fb_px(fb, gx + 3 + col, gy + 3 + row, gc);
    if (gfoc)
        fb_draw_rrect(fb, gx - 2, gy - 2, 24, 24, r ? r + 1 : 0, t->accent, 2);
}

__attribute__((noinline)) static void render_stock_perf_home(uint16_t *fb, const ui_custom_home_state_t *st,
                                                           const ui_custom_theme_t *t)
{
    char buf[16];
    uint16_t ink_on_acc = t->bg;
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);
    draw_top_status_right(fb, st, t, ink_on_acc, true);

    if (st->perf_focus) {
        bool selected = st->perf_focus == 9;
        fb_draw_aa(fb, 8, 1, "<<", selected ? t->accent : t->muted, &font_small);
    }
    if (st->has_menu_icon) {
        int x = st->perf_focus ? 36 : 10;
        for (int i = 0; i < 3; i++)
            fb_fill_rect(fb, x, 5 + i * 4, 16, 2, t->text);
        if (st->perf_focus == 5) fb_fill_rect(fb, x, 17, 16, 2, t->accent);
    }
    if (st->stock_edited_word && st->preset_edited)
        fb_draw_aa(fb, st->has_menu_icon ? 60 : st->perf_focus ? 32 : 8, 1, "Edited", t->accent, &font_small);

    if (st->has_preset_page)
        draw_perf_gear_btn(fb, st->show_scenes ? 214 : 288, 22, st->perf_focus == 4, t);
    if (st->show_scenes) {
        bool selected = st->perf_focus == 2 || st->perf_focus == 3;
        if (selected)
            fb_rframe_aa(fb, 238, 19, 75, 26, 6, 2, t->accent,
                         st->perf_focus == 3 ? blend565(t->bg, t->accent, 80) : t->bg);
        for (int i = 0; i < 4; i++) {
            int x = 243 + i * 17;
            bool active = st->active_scene == i;
            buf[0] = (char)('1' + i);
            buf[1] = '\0';
            fb_rbox_aa(fb, x, 22, 14, 20, 3, active ? t->accent : t->surface);
            fb_draw_aa_centered(fb, x + 7, 22 + (20 - font_small.height) / 2, buf,
                                active ? ink_on_acc : t->muted, &font_small);
        }
    }

    if (st->preset_num) {
        c_put_pad2(buf, st->preset_num);
        int w = fb_measure_aa(buf, &font_title);
        if (st->perf_focus == 1)
            fb_rframe_aa(fb, (UI_CUSTOM_W - w) / 2 - 8, 31, w + 16,
                         font_title.height + 6, 6, 2, t->accent, t->bg);
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, 34, buf, t->accent, &font_title);
    }

    const char *name = st->stock_name[0] ? st->stock_name : "No preset";
    bool star = st->preset_edited && !st->stock_edited_word;
    int maxw = UI_CUSTOM_W - 24 - (star ? fb_measure_aa("*", &font_huge) + 2 : 0);
    const struct lcd_font *f = st->stock_name_size == 2 ? &font_title
                             : st->stock_name_size == 1 ? &font_big : &font_huge;
    if (f == &font_huge && fb_measure_aa(name, f) > maxw) f = &font_big;
    if (f == &font_big && fb_measure_aa(name, f) > maxw) f = &font_title;
    int tw = fb_measure_aa(name, f);
    if (tw > maxw) tw = maxw;
    int total = tw + (star ? fb_measure_aa("*", f) + 2 : 0);
    int nx = (UI_CUSTOM_W - total) / 2;
    int ny = 64 + (56 - f->height) / 2 + (f == &font_huge ? 0 : 3);
    if (st->perf_focus == 10)
        fb_rframe_aa(fb, nx - 10, 64, total + 20, 56, 10, 2, t->accent, t->bg);
    fb_draw_rle_aa(fb, nx, ny, name, st->preset_num ? t->text : t->dim, f, maxw);
    if (star)
        fb_draw_rle_aa(fb, nx + tw + 2, ny, "*", t->accent, f, 0);

    if (st->show_scenes && !st->preset_pending) {
        c_put_u(c_put(buf, "Scene "), st->active_scene + 1);
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, 126, buf, t->muted, &font_body);
    }

    const int sx = 8, sy = 158, sw = UI_CUSTOM_W - 16, sh = 42, ym = sy + sh / 2;
    bool focused = st->perf_focus == 6;
    if (focused) fb_rframe_aa(fb, sx, sy, sw, sh, 10, 2, t->accent, t->surface);
    else fb_rbox_aa(fb, sx, sy, sw, sh, 10, t->surface);
    fb_draw_aa(fb, UI_CUSTOM_W - 26, ym - font_small.height / 2, ">>",
               focused ? t->accent : t->muted, &font_small);

    int n = st->block_count > UI_CUSTOM_MAX_BLOCKS ? UI_CUSTOM_MAX_BLOCKS : st->block_count;
    if (st->has_split) {
        draw_perf_split_strip(fb, st, t, ink_on_acc);
    } else if (!n) {
        fb_draw_aa_centered(fb, 152, ym - font_small.height / 2, "No blocks", t->muted, &font_small);
    } else {
        const int W = sw - 40;
        int z = 16, g = 8;
        while (n * z + (n - 1) * g > W && g > 4) g--;
        while (n * z + (n - 1) * g > W && z > 6) z--;
        int x = sx + 12 + (W - (n * z + (n - 1) * g)) / 2;
        uint16_t wire = blend565(t->dim, t->muted, 128);
        for (int i = 0; i < n; i++) {
            const ui_custom_block_t *b = &st->blocks[i];
            draw_perf_chain_block(fb, x, ym - z / 2, z, z, b, b->active, t, ink_on_acc, 0, false);
            if (i + 1 < n) draw_chain_wire_h(fb, x + z + 1, ym, g - 2, wire);
            x += z + g;
        }
    }

    if (st->stock_show_bar) {
        fb_rbox_aa(fb, 6, 210, UI_CUSTOM_W - 12, 26, 8, t->surface);
        const char *tag = st->fs[0].mode;
        int tw = fb_measure_aa(tag, &font_small);
        int x = (UI_CUSTOM_W - tw) / 2;
        if (st->stock_fs_tag_bg)
            fb_rbox_aa(fb, x - 6, 214, tw + 12, 18, 6, st->stock_fs_tag_bg);
        fb_draw_aa(fb, x, 214, tag, st->stock_fs_tag_bg ? UI_RGB565(16, 16, 20) : t->accent, &font_small);
        fb_draw_aa(fb, 14, 214, "<", t->muted, &font_small);
        fb_draw_aa(fb, UI_CUSTOM_W - 20, 214, ">", t->muted, &font_small);
        fb_draw_aa_max(fb, 26, 212, st->fs[0].label, t->text, &font_body, x - 34);
        int w = fb_measure_aa(st->fs[1].label, &font_body);
        int xmax = UI_CUSTOM_W - 26, avail = xmax - x - tw - 8;
        if (w > avail) w = avail;
        fb_draw_aa_max(fb, xmax - w, 212, st->fs[1].label, t->text, &font_body, w);
    }
    if (st->menu_open) ui_draw_floating_menu(fb, st, t);
    if (st->hold_pct > 0) ui_draw_hold_overlay(fb, st, t);
    if (st->popup_text[0]) ui_draw_popup_toast(fb, st, t);
}

static void draw_bat_bolt(uint16_t *fb, int cx, int cy, bool filled, const ui_custom_theme_t *t)
{
    uint16_t c = filled ? (t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg) : t->amber;
    fb_fill_rect(fb, cx, cy - 3, 2, 1, c);
    fb_fill_rect(fb, cx - 1, cy - 2, 2, 2, c);
    fb_fill_rect(fb, cx - 2, cy, 5, 1, c);
    fb_fill_rect(fb, cx, cy + 1, 2, 2, c);
    fb_fill_rect(fb, cx - 1, cy + 3, 2, 1, c);
}

__attribute__((noinline)) static void draw_top_status_right(uint16_t *fb, const ui_custom_home_state_t *st,
                                                          const ui_custom_theme_t *t, uint16_t ink_on_acc, bool aa_bat)
{
    char buf[16], *o;
    bool stock = cur_style == UI_CSTYLE_STOCK;
    int xr = stock ? 312 : 314, ty = stock ? 1 : fb_aa_vcenter_y(0, 29, &font_small);
    int8_t pct = st->battery_pct;
    uint16_t bc = st->battery_charging ? t->amber
                : (pct >= 0 && pct <= (stock ? 10 : 15)) ? t->red
                : (pct < 0 || stock) ? t->muted : t->green;
    if (st->battery_mode >= 2u && (pct >= 0 || stock)) {
        o = pct >= 0 ? c_put_u(buf, (uint32_t)pct) : c_put(buf, "--");
        c_put(o, "%");
        int tw = fb_measure_aa(buf, &font_small);
        xr -= tw;
        fb_draw_aa(fb, xr, ty, buf, bc, &font_small);
        xr -= 5;
    }
    if (st->battery_mode != 2u || (pct < 0 && !stock)) {
        int bx = xr - 24, by = stock ? 3 : 8, fw = 0;
        if (aa_bat) fb_rframe_aa(fb, bx, by, 22, 13, 2, 1, bc, stock ? t->bg : t->surface);
        else fb_draw_rrect(fb, bx, by, 22, 13, 0, bc, 1);
        fb_fill_rect(fb, bx + 22, by + 4, 2, 5, bc);
        if (pct >= 0) {
            fw = (18 * (pct > 100 ? 100 : pct) + 50) / 100;
            if (pct > 0 && fw < 2) fw = 2;
            if (fw > 0) fb_fill_rect(fb, bx + 2, by + 2, fw, 9, bc);
        }
        if (stock && st->battery_mode == 0) {
            if (pct >= 0) c_put_u(buf, (uint32_t)pct);
            else c_put(buf, "--");
            int x = bx + 11 - fb_measure_text(buf, 1) / 2;
            for (const char *p = buf; *p; p++, x += 6) {
                const uint8_t *g = glyph5x7(*p);
                for (int col = 0; col < 5; col++)
                    for (int row = 0; row < 7; row++)
                        if (g[col] & (1u << row))
                            fb_px(fb, x + col, by + 3 + row, x + col < bx + 2 + fw ? t->bg : t->text);
            }
        } else if (st->battery_charging) draw_bat_bolt(fb, bx + 11, by + 6, fw >= 9, t);
        xr = bx - 8;
    }
    (void)ink_on_acc;
    if (!stock || st->usb_connected) {
        xr -= 10;
        for (int r = 0; r < 12; r++)
            for (int c = 0; c < 10; c++)
                if (ic12_usb[r] & (1u << (9 - c)))
                    fb_px(fb, xr + c, (stock ? 3 : 8) + r, st->usb_connected ? t->accent : t->muted);
        xr -= 5;
    }
    if (!stock || st->bt_connected) {
        xr -= 10;
        for (int r = 0; r < 12; r++)
            for (int c = 0; c < 10; c++)
                if (ic12_bt[r] & (1u << (9 - c)))
                    fb_px(fb, xr + c, (stock ? 3 : 9) + r, st->bt_connected ? t->accent : t->dim);
        xr -= 5;
    }
    if (stock && st->stock_show_dsp) {
        c_put(c_put_u(buf, st->dsp_load), "%");
        xr -= fb_measure_aa(buf, &font_small) + 7;
        fb_draw_aa(fb, xr, ty, buf, st->dsp_load >= 90 ? t->red : t->text, &font_small);
        fb_draw_aa(fb, xr - fb_measure_aa("DSP", &font_small) - 4, ty, "DSP", t->muted, &font_small);
    }
}

__attribute__((noinline)) static void render_brutal_perf_home(uint16_t *fb, const ui_custom_home_state_t *st,
                                                            const ui_custom_theme_t *t)
{
    char buf[48], *o;
    uint16_t ink_on_acc = (t->is_light && t->is_mono) ? t->surface
                        : (t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg);
    uint16_t ink_on_txt = t->bg;
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    /* 1. Swiss hairline grid top bar (y=0..29) */
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, 30, t->surface);
    fb_hline(fb, 0, 29, UI_CUSTOM_W, t->border);
    {
        int lx = 0, ty = fb_aa_vcenter_y(0, 29, &font_small);
        if (st->perf_focus != 0u) {
            bool bfoc = (st->perf_focus == 9u);
            fb_fill_rect(fb, 0, 0, 28, 29, bfoc ? t->accent : t->surface2);
            fb_draw_aa_centered(fb, 14, ty, "<<", bfoc ? ink_on_acc : t->text, &font_small);
            fb_vline(fb, 28, 0, 29, t->border);
            lx = 29;
        }
        if (st->has_menu_icon) {
            bool mfoc = (st->perf_focus == 5u);
            fb_fill_rect(fb, lx, 0, 28, 29, mfoc ? t->accent : t->bg);
            uint16_t mc = mfoc ? ink_on_acc : t->text;
            fb_fill_rect(fb, lx + 9, 10, 10, 2, mc);
            fb_fill_rect(fb, lx + 9, 14, 10, 2, mc);
            fb_fill_rect(fb, lx + 9, 18, 10, 2, mc);
            fb_vline(fb, lx + 28, 0, 29, t->border);
            lx += 29;
        }
        o = c_put_u(buf, st->bpm ? st->bpm : 120u);
        c_put(o, " BPM");
        fb_draw_aa(fb, lx + 7, ty, buf, t->text, &font_small);
    }
    fb_vline(fb, 124, 0, 29, t->border);
    draw_dsp_text(fb, 0, st->dsp_load, t, true);
    fb_vline(fb, 196, 0, 29, t->border);
    draw_top_status_right(fb, st, t, ink_on_acc, false);

    /* 2. Hero grid band (y=30..108): sharp inverted badge + crisp AA Swiss grotesk name */
    fb_hline(fb, 0, 108, UI_CUSTOM_W, t->border);
    fb_vline(fb, 86, 30, 78, t->border);
    if (st->preset_num > 0) c_put_pad2(buf, st->preset_num);
    else c_put(buf, "--");
    fb_fill_rect(fb, 10, 40, 66, 58, st->preset_pending ? t->amber : t->accent);
    if (st->perf_focus == 1u) fb_draw_rrect(fb, 8, 38, 70, 62, 0, t->text, 2);
    fb_draw_text(fb, 14, 43, "PRG", ink_on_acc, 1);
    fb_draw_rle_aa(fb, 10 + (66 - fb_measure_aa(buf, &font_big)) / 2, 54, buf, ink_on_acc, &font_big, 62);
    if (st->preset_edited) {
        fb_fill_rect(fb, 274, 38, 34, 12, t->amber);
        fb_draw_text_centered(fb, 291, 41, "EDIT", ink_on_acc, 1);
    }
    {
        if (st->perf_focus == 10u) fb_draw_rrect(fb, 88, 32, 230, 74, 0, t->text, 2);
        const char *l1 = st->name_line1[0] ? st->name_line1 : "NO PRESET";
        const char *l2 = st->name_line2;
        int nm_max = st->preset_edited ? 174 : 210;
        if (!l2[0]) {
            const struct lcd_font *f = (fb_measure_aa(l1, &font_big) <= nm_max) ? &font_big : &font_title;
            fb_draw_rle_aa(fb, 96, 30 + (78 - f->height) / 2, l1, t->text, f, nm_max);
        } else {
            fb_draw_rle_aa(fb, 96, 40, l1, t->text, &font_title, nm_max);
            fb_draw_rle_aa(fb, 96, 70, l2, t->muted, &font_title, 210);
        }
        if (st->has_preset_page && st->perf_focus != 0u)
            draw_perf_gear_btn(fb, 288, 80, st->perf_focus == 4u, t);
        else {
            fb_hline(fb, 299, 95, 9, t->dim);
            fb_vline(fb, 303, 91, 9, t->dim);
        }
    }

    /* 3. Full-width sharp scene cell strip (y=109..137) */
    fb_hline(fb, 0, 137, UI_CUSTOM_W, t->border);
    if (st->show_scenes) {
        static const char *const sc_labels[4] = {"S1", "S2", "S3", "S4"};
        int cw = UI_CUSTOM_W / 4;
        for (int i = 0; i < 4; i++) {
            int sx = i * cw;
            int w = (i == 3) ? (UI_CUSTOM_W - sx) : cw;
            bool act = ((int)st->active_scene == i);
            fb_fill_rect(fb, sx, 109, w, 28, act ? t->text : t->bg);
            if (i > 0) fb_vline(fb, sx, 109, 28, t->border);
            fb_draw_aa_centered(fb, sx + w / 2, fb_aa_vcenter_y(109, 28, &font_small),
                                sc_labels[i], act ? ink_on_txt : t->muted, &font_small);
            if (act) fb_fill_rect(fb, sx, 134, w, 3, t->accent);
        }
        if (st->perf_focus == 2u || st->perf_focus == 3u)
            fb_draw_rrect(fb, 0, 108, UI_CUSTOM_W, 30, 0, t->accent, 2);
    }

    /* 4. Sharp rectangular signal chain with IN/OUT endpoints & slot indices (y=138..195) */
    fb_hline(fb, 0, 195, UI_CUSTOM_W, t->border);
    if (st->perf_focus == 6u) fb_draw_rrect(fb, 0, 138, UI_CUSTOM_W, 57, 0, t->accent, 2);
    if (st->block_count == 0) {
        fb_draw_aa_centered(fb, 160, fb_aa_vcenter_y(138, 57, &font_small), "EMPTY CHAIN", t->dim, &font_small);
    } else if (st->has_split) {
        draw_perf_split_strip(fb, st, t, ink_on_acc);
    } else {
        int n = st->block_count > UI_CUSTOM_MAX_BLOCKS ? UI_CUSTOM_MAX_BLOCKS : st->block_count;
        int pw = 38, pg = 6, ph = 24;
        while (n * pw + (n - 1) * pg > 260 && pg > 2) pg--;
        while (n * pw + (n - 1) * pg > 260 && pw > 24) pw--;
        int total_w = n * pw + (n - 1) * pg;
        int start_x = (UI_CUSTOM_W - total_w) / 2;
        int py = 152;
        fb_draw_text(fb, start_x - 19, py + 8, "IN", t->dim, 1);
        fb_hline(fb, start_x - 6, py + ph / 2, total_w + 12, t->border);
        fb_draw_text(fb, start_x + total_w + 8, py + 8, "OUT", t->dim, 1);
        for (int i = 0; i < n; i++) {
            const ui_custom_block_t *b = &st->blocks[i];
            int px = start_x + i * (pw + pg);
            draw_perf_chain_block(fb, px, py, pw, ph, b, b->active, t, ink_on_acc, 0, false);
            c_put_pad2(buf, (uint32_t)(i + 1));
            fb_draw_text_centered(fb, px + pw / 2, py + ph + 4, buf, t->dim, 1);
        }
    }

    /* 5. Full-bleed split FS1 / FS2 footer (y=196..239) */
    fb_fill_rect(fb, 0, 196, UI_CUSTOM_W, 44, t->surface);
    fb_vline(fb, UI_CUSTOM_W / 2, 196, 44, t->border);
    for (int i = 0; i < 2; i++) {
        int fx = i * (UI_CUSTOM_W / 2);
        const ui_custom_fs_card_t *fs = &st->fs[i];
        uint16_t lc = fs->led_color ? fs->led_color : t->dim;
        fb_fill_rect(fb, fx + 12, 213, 10, 10, lc);
        fb_fill_rect(fb, fx + 15, 216, 4, 4, ink_on_acc);
        fb_draw_text(fb, fx + 28, 206, (i == 0) ? "FS01" : "FS02", t->dim, 1);
        if (fs->label[0])
            fb_draw_aa_max(fb, fx + 28, 215, fs->label, t->text, &font_body, 122);
    }

    if (st->menu_open) ui_draw_floating_menu(fb, st, t);
    if (st->hold_pct > 0) ui_draw_hold_overlay(fb, st, t);
    if (st->popup_text[0]) ui_draw_popup_toast(fb, st, t);
}

__attribute__((noinline)) static void render_soft_perf_home(uint16_t *fb, const ui_custom_home_state_t *st,
                                                          const ui_custom_theme_t *t)
{
    char buf[48], *o;
    uint16_t ink_on_acc = (t->is_light && t->is_mono) ? t->surface
                        : (t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg);
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    /* 1. Soft floating top pill bar (y=4..29, r=10, borderless) */
    fb_rbox_aa(fb, 6, 4, UI_CUSTOM_W - 12, 25, 10, t->surface);
    {
        int lx = 12, ty = fb_aa_vcenter_y(4, 25, &font_small);
        if (st->perf_focus != 0u) {
            bool bfoc = (st->perf_focus == 9u);
            fb_rbox_aa(fb, 10, 7, 22, 19, 8, bfoc ? t->accent : t->surface2);
            fb_draw_aa_centered(fb, 21, fb_aa_vcenter_y(7, 19, &font_small), "<<",
                                bfoc ? ink_on_acc : t->accent, &font_small);
            lx = 36;
        }
        if (st->has_menu_icon) {
            bool mfoc = (st->perf_focus == 5u);
            fb_rbox_aa(fb, lx, 7, 20, 19, 7, mfoc ? t->accent : t->surface2);
            uint16_t mc = mfoc ? ink_on_acc : t->text;
            fb_fill_rect(fb, lx + 5, 12, 10, 2, mc);
            fb_fill_rect(fb, lx + 5, 16, 10, 2, mc);
            fb_fill_rect(fb, lx + 5, 20, 10, 2, mc);
            lx += 26;
        }
        o = c_put_u(buf, st->bpm ? st->bpm : 120u);
        c_put(o, " BPM");
        fb_draw_aa(fb, lx, ty, buf, t->muted, &font_small);
    }
    draw_dsp_text(fb, 0, st->dsp_load, t, true);
    {
        int xr = 308, ty = fb_aa_vcenter_y(4, 25, &font_small);
        int8_t pct = st->battery_pct;
        uint16_t bc = st->battery_charging ? t->amber
                    : (pct >= 0 && pct <= 15) ? t->red
                    : (pct < 0) ? t->muted : t->green;
        if (st->battery_mode >= 2u && pct >= 0) {
            o = c_put_u(buf, (uint32_t)pct);
            c_put(o, "%");
            int tw = fb_measure_aa(buf, &font_small);
            xr -= tw;
            fb_draw_aa(fb, xr, ty, buf, bc, &font_small);
            xr -= 5;
        }
        if (st->battery_mode != 2u || pct < 0) {
            int bx = xr - 22, by = 11, fw = 0;
            fb_rframe_aa(fb, bx, by, 20, 11, 3, 1, bc, t->surface);
            fb_rbox_aa(fb, bx + 20, by + 3, 2, 5, 1, bc);
            if (pct >= 0) {
                fw = (16 * (pct > 100 ? 100 : pct) + 50) / 100;
                if (fw > 0) fb_rbox_aa(fb, bx + 2, by + 2, fw, 7, 2, bc);
            }
            if (st->battery_charging) draw_bat_bolt(fb, bx + 10, by + 5, fw >= 8, t);
            xr = bx - 8;
        }
        fb_rbox_aa(fb, xr - 6, 13, 6, 6, 3, st->usb_connected ? t->green : t->dim);
        fb_rbox_aa(fb, xr - 16, 13, 6, 6, 3, st->bt_connected ? t->accent : t->dim);
    }

    /* 2. Soft elevated Hero Card (x=8, y=38, w=304, h=64, r=12) */
    fb_rbox_aa(fb, 8, 38, 304, 64, 12, t->surface);
    if (st->preset_num > 0) c_put_pad2(buf, st->preset_num);
    else c_put(buf, "--");
    fb_rbox_aa(fb, 18, 49, 52, 42, 10, st->preset_pending ? t->amber : t->surface2);
    fb_draw_aa_centered(fb, 44, fb_aa_vcenter_y(49, 42, &font_title), buf,
                        st->preset_pending ? ink_on_acc : t->accent, &font_title);
    if (st->perf_focus == 1u)
        fb_draw_rrect(fb, 16, 47, 56, 46, 11, t->accent, 2);
    o = buf;
    *o = '\0';
    if (st->name_line1[0]) o = c_put(o, st->name_line1);
    if (st->name_line2[0]) {
        if (st->name_line1[0]) *o++ = ' ';
        c_put(o, st->name_line2);
    }
    if (!buf[0]) c_put(buf, "No preset");
    {
        const struct lcd_font *f = (fb_measure_aa(buf, &font_big) <= 206) ? &font_big
                                 : (fb_measure_aa(buf, &font_title) <= 206) ? &font_title
                                 : &font_body;
        int ny = 38 + (64 - f->height) / 2;
        fb_draw_rle_aa(fb, 82, ny, buf, t->text, f, 206);
        if (st->preset_edited) {
            fb_rbox_aa(fb, 290, 46, 12, 12, 6, t->surface2);
            fb_rbox_aa(fb, 293, 49, 6, 6, 3, t->accent);
        }
        if (st->perf_focus == 10u)
            fb_draw_rrect(fb, 76, 44, 228, 52, 10, t->accent, 2);
    }

    /* 3. Soft Material 3 segmented Scene pill track (y=110, h=30, r=12) */
    if (st->show_scenes) {
        static const char *const sc_labels[4] = {"S1", "S2", "S3", "S4"};
        const int sw = 48, sg = 4, track_w = 4 * sw + 3 * sg + 8;
        const int tx0 = (UI_CUSTOM_W - track_w) / 2;
        fb_rbox_aa(fb, tx0, 110, track_w, 30, 12, t->surface);
        for (int i = 0; i < 4; i++) {
            int sx = tx0 + 4 + i * (sw + sg);
            bool act = ((int)st->active_scene == i);
            if (act) fb_rbox_aa(fb, sx, 114, sw, 22, 9, t->accent);
            fb_draw_aa_centered(fb, sx + sw / 2, fb_aa_vcenter_y(114, 22, &font_small),
                                sc_labels[i], act ? ink_on_acc : t->muted, &font_small);
        }
        if (st->perf_focus == 2u || st->perf_focus == 3u)
            fb_draw_rrect(fb, tx0 - 1, 109, track_w + 2, 32, 12, t->accent, 2);
    }
    if (st->has_preset_page && st->perf_focus != 0u)
        draw_perf_gear_btn(fb, 286, 115, st->perf_focus == 4u, t);

    /* 4. Soft tinted borderless Signal Chain pills on continuous rail (y=151..185) */
    if (st->block_count == 0) {
        fb_rbox_aa(fb, 100, 155, 120, 28, 10, t->surface);
        fb_draw_aa_centered(fb, 160, fb_aa_vcenter_y(155, 28, &font_small), "Empty chain", t->dim, &font_small);
    } else if (st->has_split) {
        draw_perf_split_strip(fb, st, t, ink_on_acc);
    } else {
        int n = st->block_count > UI_CUSTOM_MAX_BLOCKS ? UI_CUSTOM_MAX_BLOCKS : st->block_count;
        int pw = 42, pg = 7, ph = 32;
        while (n * pw + (n - 1) * pg > 296 && pg > 3) pg--;
        while (n * pw + (n - 1) * pg > 296 && pw > 26) pw--;
        int total_w = n * pw + (n - 1) * pg;
        int start_x = (UI_CUSTOM_W - total_w) / 2;
        int py = 152;
        if (n > 1)
            fb_rbox_aa(fb, start_x + pw / 2, py + ph / 2 - 1, total_w - pw, 3, 1, t->surface2);
        for (int i = 0; i < n; i++) {
            const ui_custom_block_t *b = &st->blocks[i];
            int px = start_x + i * (pw + pg);
            draw_perf_chain_block(fb, px, py, pw, ph, b, b->active, t, ink_on_acc, 0, false);
        }
    }
    if (st->perf_focus == 6u) fb_draw_rrect(fb, 6, 148, 308, 40, 12, t->accent, 2);

    /* 5. Plump soft FS1 / FS2 cards with circular LED halo (y=198..230, r=12) */
    for (int i = 0; i < 2; i++) {
        int fx = (i == 0) ? 8 : 164, fw = 148, fy = 198, fh = 32;
        const ui_custom_fs_card_t *fs = &st->fs[i];
        uint16_t lc = fs->led_color ? fs->led_color : t->dim;
        fb_rbox_aa(fb, fx, fy, fw, fh, 12, t->surface);
        fb_rbox_aa(fb, fx + 10, fy + 10, 12, 12, 6, t->surface2);
        fb_rbox_aa(fb, fx + 13, fy + 13, 6, 6, 3, lc);
        fb_draw_aa(fb, fx + 28, fb_aa_vcenter_y(fy, fh, &font_small), (i == 0) ? "FS1" : "FS2", t->muted, &font_small);
        if (fs->label[0])
            fb_draw_aa_max(fb, fx + 56, fb_aa_vcenter_y(fy, fh, &font_small), fs->label, t->text, &font_small, fw - 64);
    }

    if (st->menu_open) ui_draw_floating_menu(fb, st, t);
    if (st->hold_pct > 0) ui_draw_hold_overlay(fb, st, t);
    if (st->popup_text[0]) ui_draw_popup_toast(fb, st, t);
}

uint16_t blend565(uint16_t dst, uint16_t src, int alpha256)
{
    int dr = (dst >> 11) & 31, dg = (dst >> 5) & 63, db = dst & 31;
    int sr = (src >> 11) & 31, sg = (src >> 5) & 63, sb = src & 31;
    int r = dr + (((sr - dr) * alpha256) >> 8);
    int g = dg + (((sg - dg) * alpha256) >> 8);
    int b = db + (((sb - db) * alpha256) >> 8);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

/* Smooth dithered ambient luminous backdrop so frosted glass has depth with zero RGB565 banding */
__attribute__((noinline)) static void fb_glass_backdrop(uint16_t *fb, const ui_custom_theme_t *t)
{
    uint16_t orb1 = t->accent;
    uint16_t orb2 = t->is_mono ? t->surface2
                  : blend565(t->accent, UI_RGB565(0x5E, 0x5C, 0xE6), 176); /* Apple indigo */
    uint16_t orb3 = t->is_mono ? t->muted
                  : blend565(t->accent, t->is_light ? UI_RGB565(0xE0, 0xE7, 0xFF) : UI_RGB565(0x9E, 0x7A, 0xFF), 130);
    static const int8_t bayer[4] = {-3, 3, 1, -1};
    int k1 = t->is_light ? 58 : 80;
    int k2 = t->is_light ? 54 : 78;
    int k3 = t->is_light ? 26 : 36;
    for (int y = 0; y < UI_CUSTOM_H; y++) {
        int dy1 = y - 42, dy2 = y - 186, dy3 = y - 110;
        int y1 = dy1 * dy1, y2 = dy2 * dy2, y3 = dy3 * dy3;
        uint16_t *row = fb + y * UI_CUSTOM_W;
        for (int x = 0; x < UI_CUSTOM_W; x++) {
            int dth = bayer[((y & 1) << 1) | (x & 1)];
            uint16_t c = t->bg;
            int dx1 = x - 58, d1 = dx1 * dx1 + y1;
            if (d1 < 28000) {
                int a = ((28000 - d1) * k1) / 28000 + dth;
                if (a > 0) c = blend565(c, orb1, a > 255 ? 255 : a);
            }
            int dx2 = x - 266, d2 = dx2 * dx2 + y2;
            if (d2 < 30000) {
                int a = ((30000 - d2) * k2) / 30000 + dth;
                if (a > 0) c = blend565(c, orb2, a > 255 ? 255 : a);
            }
            int dx3 = x - 168, d3 = dx3 * dx3 + y3;
            if (d3 < 18000) {
                int a = ((18000 - d3) * k3) / 18000 + dth;
                if (a > 0) c = blend565(c, orb3, a > 255 ? 255 : a);
            }
            row[x] = c;
        }
    }
}

/* Frosted translucent Liquid Glass capsule: 4x4 AA corners, floating drop shadow, specular sheen & optical rim */
__attribute__((noinline)) void fb_glass_panel(uint16_t *fb, int x, int y, int w, int h, int r,
                                                   uint16_t tint, int alpha, bool bright_rim, bool focus_ring, uint16_t acc)
{
    if (w <= 0 || h <= 0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    uint16_t white = UI_RGB565(0xFF, 0xFF, 0xFF);
    uint16_t black = UI_RGB565(0x00, 0x00, 0x00);
    int R = 8 * r, R2 = R * R;

    /* Subtle floating contact shadow below capsule */
    if (h >= 20 && y + h < UI_CUSTOM_H) {
        int sy = y + h;
        int sx0 = x + r, sx1 = x + w - r;
        if (sx0 < 0) sx0 = 0;
        if (sx1 > UI_CUSTOM_W) sx1 = UI_CUSTOM_W;
        for (int px = sx0; px < sx1; px++)
            fb[sy * UI_CUSTOM_W + px] = blend565(fb[sy * UI_CUSTOM_W + px], black, 64);
    }

    for (int i = 0; i < h; i++) {
        int Y = y + i;
        if (Y < 0 || Y >= UI_CUSTOM_H) continue;
        int cy = (i < r) ? i : (i >= h - r ? h - 1 - i : -1);
        int edge_k = 0;
        if (cy >= 0) {
            for (int k = 0; k < r; k++) {
                int cv = 0;
                for (int sy = 0; sy < 4; sy++) {
                    int dy = R - (8 * cy + 2 * sy + 1);
                    int dy2 = dy * dy;
                    for (int sx = 0; sx < 4; sx++) {
                        int dx = R - (8 * k + 2 * sx + 1);
                        cv += (dx * dx + dy2 <= R2);
                    }
                }
                if (cv == 16) { edge_k = k; break; }
                edge_k = k + 1;
                if (cv > 0) {
                    int la = (alpha * cv) / 16;
                    int lx = x + k, rx = x + w - 1 - k;
                    if (lx >= 0 && lx < UI_CUSTOM_W) {
                        uint16_t p = blend565(fb[Y * UI_CUSTOM_W + lx], tint, la);
                        if (bright_rim) p = blend565(p, focus_ring ? acc : white, (i < h / 2 ? 128 : 42) * cv / 16);
                        fb[Y * UI_CUSTOM_W + lx] = p;
                    }
                    if (rx != lx && rx >= 0 && rx < UI_CUSTOM_W) {
                        uint16_t p = blend565(fb[Y * UI_CUSTOM_W + rx], tint, la);
                        if (bright_rim) p = blend565(p, focus_ring ? acc : white, (i < h / 2 ? 104 : 58) * cv / 16);
                        fb[Y * UI_CUSTOM_W + rx] = p;
                    }
                }
            }
        }
        /* Layered vertical optical sheen (crisp specular band near top, subtle bounce near bottom) */
        int sheen = (i == 1) ? 58 : (i == 2 ? 34 : (i < h / 3 ? 18 : 0));
        int bot_bounce = (i == h - 2) ? 26 : 0;
        int x0 = x + edge_k, x1 = x + w - edge_k;
        if (x0 < 0) x0 = 0;
        if (x1 > UI_CUSTOM_W) x1 = UI_CUSTOM_W;
        uint16_t *row = fb + Y * UI_CUSTOM_W;
        for (int px = x0; px < x1; px++) {
            uint16_t p = blend565(row[px], tint, alpha);
            if (sheen > 0) p = blend565(p, white, sheen);
            if (bot_bounce > 0) p = blend565(p, white, bot_bounce);
            bool on_top = (i == 0);
            bool on_bot = (i == h - 1);
            bool on_side = (px == x0 || px == x1 - 1) && (cy < 0);
            if (focus_ring && (on_top || on_bot || on_side || i == 1 || i == h - 2))
                p = acc;
            else if (bright_rim && on_top)
                p = blend565(p, white, 152);
            else if (bright_rim && on_bot)
                p = blend565(p, white, 54);
            else if (bright_rim && on_side)
                p = blend565(p, white, 64);
            row[px] = p;
        }
    }
}

__attribute__((noinline)) static void render_glass_perf_home(uint16_t *fb, const ui_custom_home_state_t *st,
                                                           const ui_custom_theme_t *t)
{
    char buf[48], *o;
    uint16_t white = UI_RGB565(0xFF, 0xFF, 0xFF);
    uint16_t ink_on_acc = (t->is_light && t->is_mono) ? t->surface
                        : (t->is_light ? white : t->bg);
    uint16_t glass_tint = blend565(t->surface, t->text, 18);

    /* 0. Dithered luminous ambient backdrop behind all glass layers */
    fb_glass_backdrop(fb, t);

    /* 1. Floating Liquid Glass Top Capsule (x=8, y=5, w=304, h=24, r=12) */
    fb_glass_panel(fb, 8, 5, UI_CUSTOM_W - 16, 24, 12, glass_tint, 130, true, false, t->accent);
    {
        int lx = 14, ty = fb_aa_vcenter_y(5, 24, &font_small);
        if (st->perf_focus != 0u) {
            bool bfoc = (st->perf_focus == 9u);
            fb_glass_panel(fb, 11, 8, 22, 18, 9, bfoc ? t->accent : glass_tint, bfoc ? 210 : 120, true, bfoc, t->text);
            fb_draw_aa_centered(fb, 22, fb_aa_vcenter_y(8, 18, &font_small), "<<",
                                bfoc ? ink_on_acc : t->accent, &font_small);
            lx = 37;
        }
        if (st->has_menu_icon) {
            bool mfoc = (st->perf_focus == 5u);
            fb_glass_panel(fb, lx, 8, 20, 18, 9, mfoc ? t->accent : glass_tint, mfoc ? 210 : 115, true, mfoc, t->text);
            uint16_t mc = mfoc ? ink_on_acc : t->text;
            fb_fill_rect(fb, lx + 5, 13, 10, 2, mc);
            fb_fill_rect(fb, lx + 5, 17, 10, 2, mc);
            fb_fill_rect(fb, lx + 5, 21, 10, 2, mc);
            lx += 25;
        }
        o = c_put_u(buf, st->bpm ? st->bpm : 120u);
        c_put(o, " BPM");
        fb_draw_aa(fb, lx, ty, buf, t->text, &font_small);
    }
    draw_dsp_text(fb, 0, st->dsp_load, t, true);
    {
        int xr = 304, ty = fb_aa_vcenter_y(5, 24, &font_small);
        int8_t pct = st->battery_pct;
        uint16_t bc = st->battery_charging ? t->amber
                    : (pct >= 0 && pct <= 15) ? t->red
                    : (pct < 0) ? t->muted : t->green;
        if (st->battery_mode >= 2u && pct >= 0) {
            o = c_put_u(buf, (uint32_t)pct);
            c_put(o, "%");
            int tw = fb_measure_aa(buf, &font_small);
            xr -= tw;
            fb_draw_aa(fb, xr, ty, buf, bc, &font_small);
            xr -= 5;
        }
        if (st->battery_mode != 2u || pct < 0) {
            int bx = xr - 22, by = 11, fw = 0;
            fb_rframe_aa(fb, bx, by, 20, 11, 3, 1, bc, glass_tint);
            fb_rbox_aa(fb, bx + 20, by + 3, 2, 5, 1, bc);
            if (pct >= 0) {
                fw = (16 * (pct > 100 ? 100 : pct) + 50) / 100;
                if (fw > 0) fb_rbox_aa(fb, bx + 2, by + 2, fw, 7, 2, bc);
            }
            if (st->battery_charging) draw_bat_bolt(fb, bx + 10, by + 5, fw >= 8, t);
            xr = bx - 7;
        }
        xr -= 10;
        for (int r = 0; r < 12; r++)
            for (int c = 0; c < 10; c++)
                if (ic12_usb[r] & (1u << (9 - c))) fb_px(fb, xr + c, 11 + r, st->usb_connected ? t->accent : t->muted);
        xr -= 14;
        for (int r = 0; r < 12; r++)
            for (int c = 0; c < 10; c++)
                if (ic12_bt[r] & (1u << (9 - c))) fb_px(fb, xr + c, 12 + r, st->bt_connected ? t->accent : t->dim);
    }

    /* 2. Main Frosted Glass Hero Card (x=10, y=38, w=300, h=66, r=14) */
    fb_glass_panel(fb, 10, 38, 300, 66, 14, glass_tint, 134, true, false, t->accent);
    if (st->preset_num > 0) c_put_pad2(buf, st->preset_num);
    else c_put(buf, "--");
    fb_glass_panel(fb, 20, 49, 54, 44, 12, st->preset_pending ? t->amber : t->accent,
                   st->preset_pending ? 195 : 138, true, st->perf_focus == 1u, t->accent);
    fb_draw_aa_centered(fb, 47, fb_aa_vcenter_y(49, 44, &font_title), buf,
                        st->preset_pending ? ink_on_acc : white, &font_title);
    /* Subtle vertical optical divider between preset badge and name */
    for (int dy = 48; dy < 94; dy++)
        fb[dy * UI_CUSTOM_W + 81] = blend565(fb[dy * UI_CUSTOM_W + 81], white, 34);
    o = buf;
    *o = '\0';
    if (st->name_line1[0]) o = c_put(o, st->name_line1);
    if (st->name_line2[0]) {
        if (st->name_line1[0]) *o++ = ' ';
        c_put(o, st->name_line2);
    }
    if (!buf[0]) c_put(buf, "No preset");
    {
        const struct lcd_font *f = (fb_measure_aa(buf, &font_big) <= 198) ? &font_big
                                 : (fb_measure_aa(buf, &font_title) <= 198) ? &font_title
                                 : &font_body;
        int ny = 38 + (66 - f->height) / 2;
        fb_draw_rle_aa(fb, 89, ny, buf, t->text, f, 198);
        if (st->preset_edited) {
            fb_glass_panel(fb, 289, 46, 12, 12, 6, t->amber, 180, true, false, t->amber);
            fb_rbox_aa(fb, 292, 49, 6, 6, 3, t->amber);
            fb_px(fb, 293, 50, white);
        }
        if (st->perf_focus == 10u)
            fb_draw_rrect(fb, 84, 44, 218, 54, 10, t->accent, 2);
    }

    /* 3. Floating Liquid Glass Segmented Scene Control with proud raised active lens */
    if (st->show_scenes) {
        static const char *const sc_labels[4] = {"S1", "S2", "S3", "S4"};
        const int sw = 48, sg = 4, track_w = 4 * sw + 3 * sg + 8;
        const int tx0 = (UI_CUSTOM_W - track_w) / 2;
        bool sc_foc = (st->perf_focus == 2u || st->perf_focus == 3u);
        fb_glass_panel(fb, tx0, 114, track_w, 28, 14, glass_tint, 122, true, sc_foc, t->accent);
        for (int i = 0; i < 4; i++) {
            int sx = tx0 + 4 + i * (sw + sg);
            bool act = ((int)st->active_scene == i);
            if (act) fb_glass_panel(fb, sx - 1, 115, sw + 2, 26, 12, t->accent, 200, true, false, t->accent);
            fb_draw_aa_centered(fb, sx + sw / 2, fb_aa_vcenter_y(115, 26, &font_small),
                                sc_labels[i], act ? ink_on_acc : t->muted, &font_small);
        }
    }
    if (st->has_preset_page && st->perf_focus != 0u)
        draw_perf_gear_btn(fb, 286, 118, st->perf_focus == 4u, t);

    /* 4. Frosted Glass Signal Chain Capsule with luminous tinted pills */
    int cy_g = st->has_split ? 147 : 151, ch_g = st->has_split ? 46 : 38;
    fb_glass_panel(fb, 10, cy_g, 300, ch_g, 14, glass_tint, 112, true, st->perf_focus == 6u, t->accent);
    if (st->block_count == 0) {
        fb_draw_aa_centered(fb, 160, fb_aa_vcenter_y(cy_g, ch_g, &font_small), "Empty chain", t->dim, &font_small);
    } else if (st->has_split) {
        draw_perf_split_strip(fb, st, t, ink_on_acc);
    } else {
        int n = st->block_count > UI_CUSTOM_MAX_BLOCKS ? UI_CUSTOM_MAX_BLOCKS : st->block_count;
        int pw = 40, pg = 6, ph = 26;
        while (n * pw + (n - 1) * pg > 276 && pg > 3) pg--;
        while (n * pw + (n - 1) * pg > 276 && pw > 26) pw--;
        int total_w = n * pw + (n - 1) * pg;
        int start_x = (UI_CUSTOM_W - total_w) / 2;
        int py = 157;
        for (int i = 0; i < n; i++) {
            const ui_custom_block_t *b = &st->blocks[i];
            int px = start_x + i * (pw + pg);
            draw_perf_chain_block(fb, px, py, pw, ph, b, b->active, t, ink_on_acc, glass_tint, false);
            if (i + 1 < n) draw_chain_wire_h(fb, px + pw, py + ph / 2, pg, white);
        }
    }

    /* 5. Floating Glass FS1 / FS2 Capsules with specular glass-bead LED orbs (y=198..230, r=14) */
    for (int i = 0; i < 2; i++) {
        int fx = (i == 0) ? 10 : 164, fw = 146, fy = 198, fh = 32;
        const ui_custom_fs_card_t *fs = &st->fs[i];
        uint16_t lc = fs->led_color ? fs->led_color : t->dim;
        fb_glass_panel(fb, fx, fy, fw, fh, 14, glass_tint, 132, true, false, t->accent);
        fb_glass_panel(fb, fx + 9, fy + 9, 14, 14, 7, lc, 128, true, false, lc);
        fb_rbox_aa(fb, fx + 13, fy + 13, 6, 6, 3, lc);
        fb_px(fb, fx + 14, fy + 14, white);
        fb_draw_aa(fb, fx + 28, fb_aa_vcenter_y(fy, fh, &font_small), (i == 0) ? "FS1" : "FS2", t->muted, &font_small);
        if (fs->label[0])
            fb_draw_aa_max(fb, fx + 56, fb_aa_vcenter_y(fy, fh, &font_small), fs->label, t->text, &font_small, fw - 64);
    }

    if (st->menu_open) ui_draw_floating_menu(fb, st, t);
    if (st->hold_pct > 0) ui_draw_hold_overlay(fb, st, t);
    if (st->popup_text[0]) ui_draw_popup_toast(fb, st, t);
}

UI_CUSTOM_COLD void ui_render_performance_home(uint16_t *fb, const ui_custom_home_state_t *st,
                                               const ui_custom_theme_t *t)
{
    if (cur_style == UI_CSTYLE_STOCK) {
        render_stock_perf_home(fb, st, t);
        return;
    }
    if (cur_style == UI_CSTYLE_BRUTAL) {
        render_brutal_perf_home(fb, st, t);
        return;
    }
    if (cur_style == UI_CSTYLE_SOFT) {
        render_soft_perf_home(fb, st, t);
        return;
    }
    if (cur_style == UI_CSTYLE_GLASS) {
        render_glass_perf_home(fb, st, t);
        return;
    }
    char buf[24];
    uint16_t ink_on_acc = (t->is_light && t->is_mono) ? t->surface
                        : (t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg);
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    /* 1. Top Bar (y = 0..29, h = 30, visual center = 14.5): [<<] [≡] BPM   DSP XX%   BT USB BAT% */
    draw_top_bar_frame(fb, t);

    {
        int lx = 6;
        int ty = fb_aa_vcenter_y(0, 29, &font_small);
        if (st->perf_focus != 0u) {
            bool bfoc = (st->perf_focus == 9u);
            fb_card_box(fb, 4, 5, 26, 19, cur_style == UI_CSTYLE_GHIBLI ? 2 : 3,
                        bfoc ? t->accent : t->surface2,
                        bfoc ? t->text : t->border, bfoc ? 2 : 1);
            fb_draw_aa_centered(fb, 17, fb_aa_vcenter_y(5, 19, &font_small), "<<",
                                bfoc ? ink_on_acc : t->accent, &font_small);
            lx = 34;
        }
        if (st->has_menu_icon) {
            bool mfoc = (st->perf_focus == 5u);
            fb_card_box(fb, lx, 5, 22, 19, cur_style == UI_CSTYLE_GHIBLI ? 2 : 3,
                        t->accent, mfoc ? t->text : t->bg, mfoc ? 2 : 1);
            fb_fill_rect(fb, lx + 6, 9, 10, 2, ink_on_acc);
            fb_fill_rect(fb, lx + 6, 13, 10, 2, ink_on_acc);
            fb_fill_rect(fb, lx + 6, 17, 10, 2, ink_on_acc);
            lx += 28;
        }
        char *o = c_put_u(buf, st->bpm ? st->bpm : 120u);
        c_put(o, " BPM");
        fb_draw_aa(fb, lx, ty, buf, t->muted, &font_small);
    }

    draw_dsp_text(fb, 0, st->dsp_load, t, true);

    {
        int xr = 314;
        int ty = fb_aa_vcenter_y(0, 29, &font_small);
        int8_t pct = st->battery_pct;
        uint16_t bc = st->battery_charging ? t->amber
                    : (pct >= 0 && pct <= 15) ? t->red
                    : (pct < 0) ? t->muted : t->green;
        uint8_t bm = st->battery_mode;
        if (bm == 0u && pct >= 0) {
            /* % inside larger 29x13 battery icon */
            int bx = xr - 29, by = 8;
            fb_draw_rrect(fb, bx, by, 27, 13, 2, bc, 1);
            fb_fill_rect(fb, bx + 27, by + 4, 2, 5, bc);
            int fw = (23 * (pct > 100 ? 100 : pct) + 50) / 100;
            if (fw > 0) fb_fill_rect(fb, bx + 2, by + 2, fw, 9, bc);
            c_put_u(buf, (uint32_t)pct);
            fb_draw_text_centered(fb, bx + 13, by + 3, buf, fw > 11 ? ink_on_acc : t->text, 1);
            if (st->battery_charging) {
                draw_bat_bolt(fb, bx - 5, by + 6, false, t);
                xr = bx - 12;
            } else {
                xr = bx - 8;
            }
        } else {
            if (bm >= 2u && pct >= 0) {
                char *o = c_put_u(buf, (uint32_t)pct);
                c_put(o, "%");
                int tw = fb_measure_aa(buf, &font_small);
                xr -= tw;
                fb_draw_aa(fb, xr, ty, buf, bc, &font_small);
                xr -= 5;
            }
            if (bm == 1u || bm == 3u || (bm != 2u && pct < 0)) {
                int bx = xr - 24, by = 8, fw = 0;
                fb_draw_rrect(fb, bx, by, 22, 13, 2, bc, 1);
                fb_fill_rect(fb, bx + 22, by + 4, 2, 5, bc);
                if (pct >= 0) {
                    fw = (18 * (pct > 100 ? 100 : pct) + 50) / 100;
                    if (pct > 0 && fw < 2) fw = 2;
                    if (fw > 0) fb_fill_rect(fb, bx + 2, by + 2, fw, 9, bc);
                }
                if (st->battery_charging) draw_bat_bolt(fb, bx + 11, by + 6, fw >= 9, t);
                xr = bx - 8;
            }
        }
        uint16_t bt_c  = st->bt_connected ? t->accent : t->dim;
        uint16_t usb_c = st->usb_connected ? t->accent : t->muted;
        xr -= 10;
        for (int r = 0; r < 12; r++)
            for (int c = 0; c < 10; c++)
                if (ic12_usb[r] & (1u << (9 - c))) fb_px(fb, xr + c, 8 + r, usb_c);
        xr -= 15;
        for (int r = 0; r < 12; r++)
            for (int c = 0; c < 10; c++)
                if (ic12_bt[r] & (1u << (9 - c))) fb_px(fb, xr + c, 9 + r, bt_c);
    }

    /* 2. Hero Area (y = 28..99): enlarged Preset Number + Preset Name */
    if (cur_style == UI_CSTYLE_GHIBLI) {
        for (int gy = 36; gy < 96; gy += 16)
            for (int gx = 14; gx < 308; gx += 16)
                fb_px(fb, gx, gy, t->surface);
    }
    {
        uint16_t num_c = st->preset_pending ? t->amber : t->accent;
        uint16_t sh_c = UI_RGB565(0x0D, 0x0C, 0x14);
        if (st->preset_num >= 100u) {
            c_put_u(buf, st->preset_num);
            int ny = st->preset_pending ? 38 : 44;
            if (cur_style == UI_CSTYLE_GHIBLI && !t->is_light) fb_draw_text(fb, 8, ny + 2, buf, sh_c, 5);
            fb_draw_text(fb, 6, ny, buf, num_c, 5);
        } else {
            if (st->preset_num > 0) c_put_pad2(buf, st->preset_num);
            else c_put(buf, "--");
            int ny = st->preset_pending ? 32 : 39;
            if (cur_style == UI_CSTYLE_GHIBLI && !t->is_light) fb_draw_text(fb, 11, ny + 2, buf, sh_c, 7);
            fb_draw_text(fb, 9, ny, buf, num_c, 7);
        }
        if (st->preset_pending) {
            fb_card_box(fb, 8, 84, 74, 16, 3, t->amber_dark, t->amber, 1);
            fb_draw_aa_centered(fb, 45, fb_aa_vcenter_y(84, 16, &font_small), "WAIT...", t->amber, &font_small);
        }
    }

    {
        if (st->perf_focus == 1u)
            fb_draw_rrect(fb, 4, 31, (st->preset_num >= 100u ? 88 : 84), 60, cur_style == UI_CSTYLE_GHIBLI ? 2 : 5, t->accent, 2);
        int box_x = (st->preset_num >= 100u) ? 98 : 94;
        int box_w = 314 - box_x;
        bool hfoc = (st->perf_focus == 10u);
        if (cur_style == UI_CSTYLE_GHIBLI) {
            if (hfoc) {
                /* Crisp 8-bit L-bracket focus frame without heavy nested box */
                int by = 30, bh = 68;
                fb_hline(fb, box_x, by, 10, t->accent); fb_vline(fb, box_x, by, 10, t->accent);
                fb_hline(fb, box_x + box_w - 10, by, 10, t->accent); fb_vline(fb, box_x + box_w - 1, by, 10, t->accent);
                fb_hline(fb, box_x, by + bh - 1, 10, t->accent); fb_vline(fb, box_x, by + bh - 10, 10, t->accent);
                fb_hline(fb, box_x + box_w - 10, by + bh - 1, 10, t->accent); fb_vline(fb, box_x + box_w - 1, by + bh - 10, 10, t->accent);
            }
        } else if (hfoc) {
            fb_card_box(fb, box_x, 28, box_w, 72, 4, t->surface, t->accent, 2);
        }

        int nx = box_x + 10, nw = box_w - 20;
        const char *l1 = st->name_line1, *l2 = st->name_line2;
        int l1_end = nx, star_y = 39;

        if (!l2[0]) {
            const char *ln = l1[0] ? l1 : "NO PRESET";
            bool s4 = fb_measure_text(ln, 4) <= nw;
            int y = s4 ? 51 : (fb_measure_text(ln, 3) <= nw ? 54 : 53);
            l1_end = draw_hero_line(fb, nx, y, nw, ln, t->text, cur_style != UI_CSTYLE_GHIBLI);
            star_y = y;
        } else {
            int l2_lim = hfoc ? (nw - 42) : nw;
            bool both4 = (cur_style != UI_CSTYLE_GHIBLI) &&
                         fb_measure_text(l1, 4) <= nw && fb_measure_text(l2, 4) <= l2_lim;
            uint16_t l2_c = (cur_style == UI_CSTYLE_GHIBLI) ? t->accent : t->text;
            l1_end = draw_hero_line(fb, nx, both4 ? 34 : 38, nw, l1, t->text, both4);
            int l2_end = draw_hero_line(fb, nx, both4 ? 66 : 65, both4 ? l2_lim : nw, l2, l2_c, both4);
            if (cur_style == UI_CSTYLE_GHIBLI) { l1_end = l2_end; star_y = 66; }
        }

        if (st->preset_edited) {
            int sx = (l1_end < 292) ? (l1_end + 6) : 292;
            fb_draw_char(fb, sx, star_y, '*', (cur_style == UI_CSTYLE_GHIBLI) ? t->amber : t->accent, 2);
        }
        if (hfoc && cur_style == UI_CSTYLE_GHIBLI) {
            fb_draw_char(fb, box_x + box_w - 18, 40, '>', t->amber, 2);
        }
    }

    /* 3. Centered Scenes Strip (S1..S4) + Preset Settings Gear (visible only when selecting) */
    {
        const int sc_w = 36, sc_gap = 5, sc_y = 104, sc_h = 26;
        const int sc_tot = 4 * sc_w + 3 * sc_gap;
        const int sc_x0 = (UI_CUSTOM_W - sc_tot) / 2;
        if (st->perf_focus == 2u && st->show_scenes) {
            fb_draw_rrect(fb, sc_x0 - 3, sc_y - 2, sc_tot + 6, sc_h + 4, 5, t->accent, 2);
        }
        if (st->show_scenes) {
            static const char *const UI_CUSTOM_RO sc_labels[4] = { "S1", "S2", "S3", "S4" };
            bool sc_pick = (st->perf_focus == 3u);
            for (int i = 0; i < 4; i++) {
                int sx = sc_x0 + i * (sc_w + sc_gap);
                bool act = ((int)st->active_scene == i);
                int ty = fb_aa_vcenter_y(sc_y, sc_h, &font_small);
                if (act) {
                    if (cur_style == UI_CSTYLE_GHIBLI) {
                        fb_card_box(fb, sx, sc_y, sc_w, sc_h, 2, t->accent, sc_pick ? t->text : t->bg, sc_pick ? 2 : 1);
                        fb_draw_aa_centered(fb, sx + sc_w / 2, ty, sc_labels[i], ink_on_acc, &font_small);
                    } else {
                        fb_card_box(fb, sx, sc_y, sc_w, sc_h, 4, sc_pick ? t->accent : t->amber_dark,
                                    sc_pick ? t->text : ((st->perf_focus == 2u) ? t->accent : t->amber), 2);
                        fb_draw_aa_centered(fb, sx + sc_w / 2, ty, sc_labels[i],
                                            sc_pick ? ink_on_acc : t->text, &font_small);
                    }
                } else {
                    fb_card_box(fb, sx, sc_y, sc_w, sc_h, cur_style == UI_CSTYLE_GHIBLI ? 2 : 4, t->surface, t->border, 1);
                    fb_draw_aa_centered(fb, sx + sc_w / 2, ty, sc_labels[i], t->muted, &font_small);
                }
            }
        }
    }
    if (st->has_preset_page && st->perf_focus != 0u) {
        static const signed char ax[8] = {16, 11, 0, -11, -16, -11, 0, 11};
        static const signed char ay[8] = {0, 11, 16, 11, 0, -11, -16, -11};
        bool gfoc = (st->perf_focus == 4u);
        int gx = 288, gy = 107;
        uint16_t gc = gfoc ? t->accent : t->muted;
        uint16_t gbg = t->bg;
        int gr = (gc >> 11) & 31, gg = (gc >> 5) & 63, gb = gc & 31;
        int br = (gbg >> 11) & 31, bg = (gbg >> 5) & 63, bb = gbg & 31;
        for (int py = 0; py < 20; py++) {
            for (int px = 0; px < 20; px++) {
                int cv = 0;
                for (int sy = 0; sy < 4; sy++) {
                    for (int sx = 0; sx < 4; sx++) {
                        int dx = (px * 4 + sx) * 2 + 1 - 80;
                        int dy = (py * 4 + sy) * 2 + 1 - 80;
                        int r2 = dx * dx + dy * dy, in = 0;
                        if (r2 < 23 * 23) continue;
                        if (r2 <= 54 * 54) in = 1;
                        else if (r2 <= 78 * 78) {
                            for (int k = 0; k < 8 && !in; k++) {
                                int along = dx * ax[k] + dy * ay[k];
                                int across = dx * ay[k] - dy * ax[k];
                                if (along > 0 && across < 15 * 16 && across > -15 * 16) in = 1;
                            }
                        }
                        cv += in;
                    }
                }
                if (cv) {
                    if (cv >= 16) fb_px(fb, gx + px, gy + py, gc);
                    else {
                        int r = br + (gr - br) * cv / 16;
                        int g = bg + (gg - bg) * cv / 16;
                        int b = bb + (gb - bb) * cv / 16;
                        fb_px(fb, gx + px, gy + py, (uint16_t)((r << 11) | (g << 5) | b));
                    }
                }
            }
        }
        if (gfoc)
            fb_draw_rrect(fb, gx - 2, gy - 2, 24, 24, cur_style == UI_CSTYLE_GHIBLI ? 2 : 5, t->accent, 2);
    }

    /* 4. Compact Chain Strip (y = 138..190, h = 52; outline only when focused) */
    if (st->perf_focus == 6u) {
        fb_card_box(fb, 6, 138, UI_CUSTOM_W - 12, 52, cur_style == UI_CSTYLE_GHIBLI ? 2 : 6,
                    t->surface, t->accent, 2);
    }

    if (st->block_count == 0) {
        fb_card_box(fb, 102, 153, 116, 22, 4, t->surface, st->perf_focus == 6u ? t->accent : t->dim, 1);
        fb_draw_aa_centered(fb, 160, fb_aa_vcenter_y(153, 22, &font_small), "EMPTY CHAIN",
                            st->perf_focus == 6u ? t->accent : t->dim, &font_small);
    } else if (st->has_split) {
        draw_perf_split_strip(fb, st, t, ink_on_acc);
    } else {
        int n = st->block_count > UI_CUSTOM_MAX_BLOCKS ? UI_CUSTOM_MAX_BLOCKS : st->block_count;
        int pill_w = 34, pill_gap = 4, pill_h = 22;
        if (n > 8) {
            pill_gap = 2;
            pill_w = (296 - (n - 1) * pill_gap) / n;
        }
        int total_w = n * pill_w + (n - 1) * pill_gap;
        int start_x = (UI_CUSTOM_W - total_w) / 2;
        int py = 153;
        if (n > 1) {
            if (cur_style == UI_CSTYLE_GHIBLI) {
                for (int wx = start_x + pill_w / 2; wx < start_x + total_w - pill_w / 2; wx += 4)
                    fb_fill_rect(fb, wx, 163, 2, 2, t->dim);
            } else {
                fb_hline(fb, start_x + pill_w / 2, 164, total_w - pill_w, t->border);
            }
        }
        for (int i = 0; i < n; i++) {
            const ui_custom_block_t *b = &st->blocks[i];
            int px = start_x + i * (pill_w + pill_gap);
            if (cur_style == UI_CSTYLE_GHIBLI) {
                if (b->active) {
                    fb_card_box(fb, px, py, pill_w, pill_h, 2, b->color, t->bg, 1);
                    fb_fill_rect(fb, px + pill_w / 2 - 2, py + 2, 4, 2, t->text);
                    if (fb_measure_aa(b->id, &font_small) <= pill_w - 4)
                        fb_draw_aa_centered(fb, px + pill_w / 2, fb_aa_vcenter_y(py + 2, pill_h - 2, &font_small), b->id, ink_on_acc, &font_small);
                    else
                        fb_draw_text_centered(fb, px + pill_w / 2, py + 9, b->id, ink_on_acc, 1);
                } else {
                    fb_card_box(fb, px, py, pill_w, pill_h, 2, t->surface, t->dim, 1);
                    for (int dy = 2; dy < pill_h - 2; dy++)
                        for (int dx = 2; dx < pill_w - 2; dx++)
                            if (((px + dx + py + dy) & 1) == 0) fb_px(fb, px + dx, py + dy, t->surface2);
                    if (fb_measure_aa(b->id, &font_small) <= pill_w - 4)
                        fb_draw_aa_centered(fb, px + pill_w / 2, fb_aa_vcenter_y(py, pill_h, &font_small), b->id, t->dim, &font_small);
                    else
                        fb_draw_text_centered(fb, px + pill_w / 2, py + 8, b->id, t->dim, 1);
                }
            } else {
                uint16_t tc = b->active ? t->text : t->dim;
                fb_card_box(fb, px, py, pill_w, pill_h, 4, b->active ? b->bg : t->surface,
                            b->active ? b->color : t->dim, 1);
                if (cur_style == UI_CSTYLE_STOCK && b->active)
                    fb_fill_rect(fb, px + 5, py + 1, pill_w - 10, 2, b->color);
                if (fb_measure_aa(b->id, &font_small) <= pill_w - 4)
                    fb_draw_aa_centered(fb, px + pill_w / 2, fb_aa_vcenter_y(py, pill_h, &font_small), b->id, tc, &font_small);
                else
                    fb_draw_text_centered(fb, px + pill_w / 2, py + 8, b->id, tc, 1);
            }
        }
    }

    /* 5. Compact Single-Line Dual Footswitch Bar (y = 198..226, h = 28) */
    draw_fs_card(fb, 8, 198, 148, 28, "FS1", &st->fs[0], t);
    draw_fs_card(fb, 164, 198, 148, 28, "FS2", &st->fs[1], t);

    /* Modal & transient overlays */
    if (st->menu_open) ui_draw_floating_menu(fb, st, t);
    if (st->hold_pct > 0) ui_draw_hold_overlay(fb, st, t);
    if (st->popup_text[0]) ui_draw_popup_toast(fb, st, t);
    if (cur_style == UI_CSTYLE_GHIBLI && !t->is_light) fb_scanlines(fb);
}

/* ---- Screen 2: Chain View (320x240) ------------------------------------------------------------ */
UI_CUSTOM_COLD static void draw_add_tile(uint16_t *fb, int x, int y, int w, int h, bool is_sel,
                                         const ui_custom_theme_t *t)
{
    fb_card_box(fb, x, y, w, h, 4, is_sel ? t->surface2 : t->surface, is_sel ? t->accent : t->border, 1);
    int cx = x + w / 2, cy = y + h / 2;
    uint16_t pc = is_sel ? t->accent : t->muted;
    fb_fill_rect(fb, cx - 4, cy - 1, 9, 2, pc);
    fb_fill_rect(fb, cx - 1, cy - 4, 2, 9, pc);
    if (is_sel)
        fb_draw_rrect(fb, x - 2, y - 2, w + 4, h + 4, 5, t->text, 2);
}

UI_CUSTOM_FN static void draw_block_tile(uint16_t *fb, int x, int y, int w, int h, int idx, bool dim_row,
                            const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    const ui_custom_block_t *b = &st->blocks[idx];
    bool is_sel = (st->chain_focus == UI_CF_BLOCK && (int)st->selected_block == idx);
    uint8_t sty = cur_style;
    bool gh = (sty == UI_CSTYLE_GHIBLI);
    bool act = b->active && !dim_row;
    bool solid = (gh || sty == UI_CSTYLE_BRUTAL || sty == UI_CSTYLE_GLASS) && act;
    int ring_r = 6;

    if (sty == UI_CSTYLE_GLASS) {
        uint16_t glass_tint = blend565(t->surface, t->text, 18);
        fb_glass_panel(fb, x, y, w, h, 10, act ? b->color : glass_tint,
                       act ? 150 : 48, true, is_sel, st->moving_block ? t->accent : t->text);
        ring_r = 10;
    } else if (sty == UI_CSTYLE_BRUTAL) {
        if (act) {
            fb_fill_rect(fb, x, y, w, h, b->color);
            fb_fill_rect(fb, x + 3, y + 3, 3, 3, t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg);
        } else {
            fb_fill_rect(fb, x, y, w, h, t->bg);
            draw_dashed_rect(fb, x, y, w, h, t->dim);
        }
        ring_r = 0;
    } else if (sty == UI_CSTYLE_SOFT) {
        fb_rbox_aa(fb, x, y, w, h, 10, act ? b->bg : t->surface);
        if (act) fb_rbox_aa(fb, x + w / 2 - 6, y + 3, 12, 3, 1, b->color);
        ring_r = 10;
    } else if (sty == UI_CSTYLE_STOCK) {
        uint16_t off = st->theme_idx == UI_CTHEME_STOCK_AUTO ? t->amber_dark : t->surface;
        fb_rbox_aa(fb, x, y, w, h, 7, act ? blend565(t->bg, b->color, 160) : off);
        fb_fill_rect(fb, x + 6, y, w - 12, 4, act ? b->color : t->dim);
        ring_r = 7;
    } else if (gh) {
        fb_card_box(fb, x, y, w, h, 2, solid ? b->color : t->surface,
                    solid ? t->bg : (b->active ? t->border : t->dim), 1);
        if (solid)
            fb_fill_rect(fb, x + w / 2 - 2, y + 2, 4, 2, t->text);
        else if (!b->active)
            for (int yy = y + 2; yy < y + h - 2; yy++)
                for (int xx = x + 2; xx < x + w - 2; xx++)
                    if (((xx >> 1) + (yy >> 1)) & 1)
                        fb_px(fb, xx, yy, t->surface2);
        ring_r = 2;
    } else {
        fb_card_box(fb, x, y, w, h, 5, act ? b->bg : t->surface,
                    b->active ? (dim_row ? t->border : b->color) : t->dim, 1);
    }

    uint16_t ink2 = (sty == UI_CSTYLE_GLASS) ? UI_RGB565(0xFF, 0xFF, 0xFF)
                  : (t->is_light && t->is_mono) ? t->surface
                  : (t->is_light ? 0xFFFF : t->bg);
    uint16_t ic_col  = !b->active ? t->dim : (dim_row ? t->muted : (solid ? ink2 : b->color));
    uint16_t lbl_col = !b->active ? t->dim : (dim_row ? t->muted : (solid ? ink2 : t->text));
    int icon_y = y + (h >= 42 ? 6 : 4);
    int lbl_y  = y + h - (h >= 42 ? 18 : 16);
    fb_draw_icon14(fb, x + (w - 14) / 2, icon_y, b->icon, ic_col);
    if (fb_measure_aa(b->id, &font_small) <= w - 4)
        fb_draw_aa_centered(fb, x + w / 2, lbl_y, b->id, lbl_col, &font_small);
    else
        fb_draw_text_centered(fb, x + w / 2, y + h - (h >= 42 ? 13 : 12), b->id, lbl_col, 1);

    if (is_sel) {
        uint16_t ring = st->moving_block ? t->accent : t->text;
        if (sty != UI_CSTYLE_GLASS)
            fb_draw_rrect(fb, x - 2, y - 2, w + 4, h + 4, ring_r, ring, 2);
        if (st->moving_block) {
            fb_draw_text(fb, x + 2, y - 10, "<", t->accent, 1);
            fb_draw_text(fb, x + w - 7, y - 10, ">", t->accent, 1);
        }
    }
}

static int s_chain_scroll = 0;

static int chain_scroll_calc(int focus_l, int focus_r, int content_w, int view_w)
{
    int max_s = content_w - view_w;
    if (max_s <= 0) { s_chain_scroll = 0; return 0; }
    if (s_chain_scroll > max_s) s_chain_scroll = max_s;
    if (s_chain_scroll < 0) s_chain_scroll = 0;
    if (focus_l >= 0) {
        if (focus_r + 6 > s_chain_scroll + view_w) s_chain_scroll = focus_r + 6 - view_w;
        if (focus_l - 6 < s_chain_scroll) s_chain_scroll = focus_l - 6;
    }
    if (s_chain_scroll > max_s) s_chain_scroll = max_s;
    if (s_chain_scroll < 0) s_chain_scroll = 0;
    return s_chain_scroll;
}

static void draw_scroll_hints(uint16_t *fb, int scroll, int max_s, int y, const ui_custom_theme_t *t)
{
    if (scroll > 0) {
        fb_fill_rrect(fb, 2, y - 5, 9, 13, 2, t->surface2);
        fb_draw_text(fb, 4, y - 2, "<", t->accent, 1);
    }
    if (scroll < max_s) {
        fb_fill_rrect(fb, UI_CUSTOM_W - 11, y - 5, 9, 13, 2, t->surface2);
        fb_draw_text(fb, UI_CUSTOM_W - 9, y - 2, ">", t->accent, 1);
    }
}

UI_CUSTOM_FN static void render_fixed_or_linear_routing(uint16_t *fb, const ui_custom_home_state_t *st,
                                           const ui_custom_theme_t *t)
{
    int n = st->block_count;
    uint16_t wire = t->muted;

    if (n == 0) {
        bool add_sel = (st->chain_focus == UI_CF_ADD || st->chain_focus == UI_CF_ADD0);
        fb_fill_rrect(fb, 48, 114, 224, 34, 5, add_sel ? t->surface2 : t->surface);
        fb_draw_rrect(fb, 48, 114, 224, 34, 5, add_sel ? t->accent : t->border, add_sel ? 2 : 1);
        fb_draw_aa_centered(fb, 160, fb_aa_vcenter_y(114, 34, &font_small), "EMPTY CHAIN (+ TO ADD)",
                            add_sel ? t->accent : t->muted, &font_small);
        return;
    }

    /* Reference 8-block 2x4 snake layout (Fixed chain without Add tiles) */
    if (!st->free_chain && n == 8) {
        static const int UI_CUSTOM_RO fx[4] = {36, 96, 156, 216};
        fb_draw_text(fb, 6, 91, "IN", t->muted, 1);
        fb_hline(fb, 20, 95, 16, wire);
        fb_hline(fb, 78, 95, 18, wire);
        fb_hline(fb, 138, 95, 18, wire);
        fb_hline(fb, 198, 95, 18, wire);

        /* Wrap-around snake wire from Row 1 to Row 2 */
        fb_hline(fb, 258, 95, 18, wire);
        fb_vline(fb, 276, 95, 32, wire);
        fb_hline(fb, 24, 127, 252, wire);
        fb_vline(fb, 24, 127, 32, wire);
        fb_hline(fb, 24, 159, 12, wire);

        fb_hline(fb, 78, 159, 18, wire);
        fb_hline(fb, 138, 159, 18, wire);
        fb_hline(fb, 198, 159, 18, wire);
        fb_hline(fb, 258, 159, 24, wire);
        fb_draw_text(fb, 285, 155, "OUT", t->muted, 1);

        for (int i = 0; i < 4; i++) draw_block_tile(fb, fx[i], 73, 42, 44, i, false, st, t);
        for (int i = 0; i < 4; i++) draw_block_tile(fb, fx[i], 137, 42, 44, 4 + i, false, st, t);
        return;
    }

    /* Single centered row for 1..4 blocks */
    if (n <= 4) {
        int tw = 44, th = 46, gap = st->has_add ? 10 : 18, add_w = 20, add_gap = 6;
        int span = n * tw + (n - 1) * gap
                 + (st->has_add0 ? (add_w + add_gap) : 0)
                 + (st->has_add  ? (add_w + add_gap) : 0);
        int x0 = (UI_CUSTOM_W - span) / 2;
        if (x0 < 28) x0 = 28;
        fb_draw_text(fb, x0 - 24, 126, "IN", t->muted, 1);
        fb_hline(fb, x0 - 10, 130, 10, wire);
        int cur_x = x0;
        if (st->has_add0) {
            draw_add_tile(fb, cur_x, 111, add_w, 38, st->chain_focus == UI_CF_ADD0, t);
            fb_hline(fb, cur_x + add_w, 130, add_gap, wire);
            cur_x += add_w + add_gap;
        }
        for (int i = 0; i < n; i++) {
            int bx = cur_x + i * (tw + gap);
            if (i + 1 < n) fb_hline(fb, bx + tw, 130, gap, wire);
            draw_block_tile(fb, bx, 107, tw, th, i, false, st, t);
        }
        cur_x += n * tw + (n - 1) * gap;
        if (st->has_add) {
            fb_hline(fb, cur_x, 130, add_gap, wire);
            cur_x += add_gap;
            draw_add_tile(fb, cur_x, 111, add_w, 38, st->chain_focus == UI_CF_ADD, t);
            cur_x += add_w;
        }
        fb_hline(fb, cur_x, 130, 10, wire);
        fb_draw_text(fb, cur_x + 13, 126, "OUT", t->muted, 1);
        return;
    }

    /* Two-row adaptive snake layout for 5..12 blocks */
    int cols = (n + 1) / 2;
    if (cols < 4) cols = 4;
    int tw = (cols <= 4) ? 42 : (cols == 5 ? 36 : 31);
    int th = 44, add_w = 18;
    int x0 = st->has_add0 ? 52 : 36;
    int avail = st->has_add0 ? 214 : 238;
    int gap = cols > 1 ? (avail - cols * tw) / (cols - 1) : 0;
    if (gap < 4) gap = 4;
    int r1 = cols < n ? cols : n;
    int r2 = n - r1;

    fb_draw_text(fb, 6, 91, "IN", t->muted, 1);
    if (st->has_add0) {
        fb_hline(fb, 20, 95, 8, wire);
        draw_add_tile(fb, 28, 77, add_w, 36, st->chain_focus == UI_CF_ADD0, t);
        fb_hline(fb, 28 + add_w, 95, x0 - (28 + add_w), wire);
    } else {
        fb_hline(fb, 20, 95, x0 - 20, wire);
    }
    for (int i = 0; i < r1; i++) {
        int bx = x0 + i * (tw + gap);
        if (i + 1 < r1) fb_hline(fb, bx + tw, 95, gap, wire);
        draw_block_tile(fb, bx, 73, tw, th, i, false, st, t);
    }
    int r1_end = x0 + (r1 - 1) * (tw + gap) + tw;
    int turn_x = r1_end + 12;
    if (turn_x > 308) turn_x = 308;
    int ret_x = st->has_add0 ? 18 : 24;
    fb_hline(fb, r1_end, 95, turn_x - r1_end, wire);
    fb_vline(fb, turn_x, 95, 32, wire);
    fb_hline(fb, ret_x, 127, turn_x - ret_x, wire);
    fb_vline(fb, ret_x, 127, 32, wire);
    fb_hline(fb, ret_x, 159, x0 - ret_x, wire);

    for (int i = 0; i < r2; i++) {
        int bx = x0 + i * (tw + gap);
        if (i + 1 < r2) fb_hline(fb, bx + tw, 159, gap, wire);
        draw_block_tile(fb, bx, 137, tw, th, r1 + i, false, st, t);
    }
    int r2_end = x0 + (r2 > 0 ? (r2 - 1) * (tw + gap) + tw : 0);
    if (st->has_add) {
        fb_hline(fb, r2_end, 159, 6, wire);
        draw_add_tile(fb, r2_end + 6, 141, add_w, 36, st->chain_focus == UI_CF_ADD, t);
        r2_end += 6 + add_w;
    }
    int out_w = (314 - r2_end >= 28) ? 10 : 6;
    fb_hline(fb, r2_end, 159, out_w, wire);
    fb_draw_text(fb, r2_end + out_w + 3, 155, r2_end + out_w + 22 <= 318 ? "OUT" : "O", t->muted, 1);
}

__attribute__((noinline)) static void render_split_view_canvas(uint16_t *fb, const ui_custom_home_state_t *st,
                                                  const ui_custom_theme_t *t)
{
    uint16_t ink_on_acc = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
    int rowa_idx[UI_CUSTOM_MAX_BLOCKS], rowb_idx[UI_CUSTOM_MAX_BLOCKS];
    int na = 0, nb = 0;

    for (int i = 0; i < st->block_count; i++) {
        if (st->blocks[i].lane == 1u) rowa_idx[na++] = i;
        else if (st->blocks[i].lane == 2u) rowb_idx[nb++] = i;
    }

    /* Sub-header inside Split View: [< BACK]  [SPL OPTIONS] */
    bool bsel = (st->chain_focus == UI_CF_BACK);
    bool ssel = (st->chain_focus == UI_CF_SPLIT);
    fb_fill_rrect(fb, 8, 66, 56, 18, 3, bsel ? t->accent : t->surface2);
    fb_draw_rrect(fb, 8, 66, 56, 18, 3, bsel ? t->text : t->border, bsel ? 2 : 1);
    fb_draw_aa_centered(fb, 36, fb_aa_vcenter_y(66, 18, &font_small), "< BACK", bsel ? ink_on_acc : t->text, &font_small);

    fb_fill_rrect(fb, 70, 66, 110, 18, 3, ssel ? t->accent : st->split_block.bg);
    fb_draw_rrect(fb, 70, 66, 110, 18, 3, ssel ? t->text : st->split_block.color, ssel ? 2 : 1);
    fb_draw_aa_centered(fb, 125, fb_aa_vcenter_y(66, 18, &font_small), "SPLIT OPTIONS",
                        ssel ? ink_on_acc : t->text, &font_small);

    fb_draw_aa(fb, 204, fb_aa_vcenter_y(66, 18, &font_small), "PARALLEL A / B", t->muted, &font_small);

    int max_ab = na > nb ? na : nb;
    const int tw = 46, th = 42, gap = 10, add_w = 24, view_x0 = 32, view_w = UI_CUSTOM_W - view_x0 - 14;
    int w_a = na * tw + (na > 0 ? (na - 1) * gap : 0) + (st->split_add_a ? (na > 0 ? gap : 0) + add_w : 0);
    int w_b = nb * tw + (nb > 0 ? (nb - 1) * gap : 0) + (st->split_add_b ? (nb > 0 ? gap : 0) + add_w : 0);
    int content_w = w_a > w_b ? w_a : w_b;
    (void)max_ab;

    int fl = -1, fr = -1;
    if (st->chain_focus == UI_CF_BLOCK) {
        int s = (int)st->selected_block;
        for (int i = 0; i < na; i++) if (rowa_idx[i] == s) { fl = i * (tw + gap); fr = fl + tw; }
        for (int i = 0; i < nb; i++) if (rowb_idx[i] == s) { fl = i * (tw + gap); fr = fl + tw; }
    } else if (st->chain_focus == UI_CF_ADDA && st->split_add_a) {
        fl = w_a - add_w; fr = w_a;
    } else if (st->chain_focus == UI_CF_ADDB && st->split_add_b) {
        fl = w_b - add_w; fr = w_b;
    }
    int scroll = chain_scroll_calc(fl, fr, content_w, view_w);
    int x0 = view_x0 - scroll;

    uint16_t wire_a = st->split_active ? t->muted : t->border;
    uint16_t wire_b = st->split_active ? t->muted : t->border;

    /* Row A (y = 53..95) */
    fb_draw_aa(fb, 10, fb_aa_vcenter_y(91, th, &font_small), "A", t->accent, &font_small);
    fb_hline(fb, 22, 112, (x0 > 22 ? x0 : 22) - 22, wire_a);
    int cur_x = x0;
    for (int i = 0; i < na; i++) {
        if (i > 0) fb_hline(fb, cur_x - gap, 112, gap, wire_a);
        draw_block_tile(fb, cur_x, 91, tw, th, rowa_idx[i], !st->split_active, st, t);
        cur_x += tw + gap;
    }
    if (st->split_add_a) {
        if (na > 0) fb_hline(fb, cur_x - gap, 112, gap, wire_a);
        draw_add_tile(fb, cur_x, 94, add_w, 36, st->chain_focus == UI_CF_ADDA, t);
        cur_x += add_w;
    } else if (na > 0) {
        cur_x -= gap;
    }
    if (cur_x < 296) fb_hline(fb, cur_x, 112, 296 - cur_x, wire_a);

    /* Row B (y = 104..146) */
    fb_draw_aa(fb, 10, fb_aa_vcenter_y(142, th, &font_small), "B", t->amber, &font_small);
    fb_hline(fb, 22, 163, (x0 > 22 ? x0 : 22) - 22, wire_b);
    cur_x = x0;
    for (int i = 0; i < nb; i++) {
        if (i > 0) fb_hline(fb, cur_x - gap, 163, gap, wire_b);
        draw_block_tile(fb, cur_x, 142, tw, th, rowb_idx[i], !st->split_active, st, t);
        cur_x += tw + gap;
    }
    if (st->split_add_b) {
        if (nb > 0) fb_hline(fb, cur_x - gap, 163, gap, wire_b);
        draw_add_tile(fb, cur_x, 145, add_w, 36, st->chain_focus == UI_CF_ADDB, t);
        cur_x += add_w;
    } else if (nb > 0) {
        cur_x -= gap;
    }
    if (cur_x < 296) fb_hline(fb, cur_x, 163, 296 - cur_x, wire_b);

    if (content_w > view_w) draw_scroll_hints(fb, scroll, content_w - view_w, 137, t);
}

__attribute__((noinline)) static void render_free_split_routing(uint16_t *fb, const ui_custom_home_state_t *st,
                                      const ui_custom_theme_t *t)
{
    if (st->split_view) {
        render_split_view_canvas(fb, st, t);
        return;
    }

    int pre_idx[UI_CUSTOM_MAX_BLOCKS], rowa_idx[UI_CUSTOM_MAX_BLOCKS];
    int rowb_idx[UI_CUSTOM_MAX_BLOCKS], post_idx[UI_CUSTOM_MAX_BLOCKS];
    int npre = 0, na = 0, nb = 0, npost = 0;

    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        if (b->lane == 1u) rowa_idx[na++] = i;
        else if (b->lane == 2u) rowb_idx[nb++] = i;
        else if (b->is_post) post_idx[npost++] = i;
        else pre_idx[npre++] = i;
    }

    bool row_b_focused = (st->chain_focus == UI_CF_BLOCK &&
                          st->selected_block >= 0 &&
                          st->selected_block < st->block_count &&
                          st->blocks[st->selected_block].lane == 2u);
    bool dim_a = !st->split_active || row_b_focused;
    bool dim_b = !st->split_active || !row_b_focused;

    uint16_t wire_main = t->muted;
    uint16_t wire_a    = dim_a ? t->border : t->muted;
    uint16_t wire_b    = dim_b ? t->border : t->muted;

    int npar = na > nb ? na : (nb > 0 ? nb : 1);
    int total_cols = npre + npar + npost;
    bool compact = (total_cols > 5) || (st->has_add && total_cols >= 5);
    int tw = compact ? 34 : (total_cols == 5 ? 36 : 40);
    int th = 42;
    int gap = compact ? 5 : 6;
    int fork_gap = compact ? 9 : 10;
    int spl_w = compact ? 22 : 24;
    int add_w = compact ? 18 : 18;
    int par_gap = compact ? 5 : 6;

    int span = total_cols * tw + spl_w
             + (npre > 1 ? (npre - 1) * gap : 0)
             + (npar > 1 ? (npar - 1) * par_gap : 0)
             + (npost > 1 ? (npost - 1) * gap : 0)
             + (npre > 0 ? 6 : 2) + fork_gap * 3 + (npost > 0 ? 6 : 2)
             + (st->has_add0 ? add_w + 4 : 0)
             + (st->has_add  ? add_w + 4 : 0);

    int view_x0 = 18, view_w = UI_CUSTOM_W - view_x0 - 20;
    int fl = -1, fr = -1;
    {
        int vx = 0;
        if (st->has_add0) {
            if (st->chain_focus == UI_CF_ADD0) { fl = vx; fr = vx + add_w; }
            vx += add_w + 4;
        }
        for (int i = 0; i < npre; i++) {
            int bx = vx + i * (tw + gap);
            if (st->chain_focus == UI_CF_BLOCK && st->selected_block == pre_idx[i]) { fl = bx; fr = bx + tw; }
        }
        if (npre > 0) vx += (npre - 1) * (tw + gap) + tw + 6;
        if (st->chain_focus == UI_CF_SPLIT) { fl = vx; fr = vx + spl_w; }
        int vspl = vx;
        int vpar = vspl + spl_w + fork_gap / 2 + fork_gap;
        for (int i = 0; i < na; i++) {
            int bx = vpar + i * (tw + par_gap);
            if (st->chain_focus == UI_CF_BLOCK && st->selected_block == rowa_idx[i]) { fl = bx; fr = bx + tw; }
        }
        for (int i = 0; i < nb; i++) {
            int bx = vpar + i * (tw + par_gap);
            if (st->chain_focus == UI_CF_BLOCK && st->selected_block == rowb_idx[i]) { fl = bx; fr = bx + tw; }
        }
        int vpost = vpar + npar * tw + (npar - 1) * par_gap + fork_gap * 2;
        for (int i = 0; i < npost; i++) {
            int bx = vpost + i * (tw + gap);
            if (st->chain_focus == UI_CF_BLOCK && st->selected_block == post_idx[i]) { fl = bx; fr = bx + tw; }
        }
        if (st->chain_focus == UI_CF_ADD && st->has_add) {
            fl = span - add_w; fr = span;
        }
    }
    int scroll = chain_scroll_calc(fl, fr, span, view_w);
    int x = (span <= view_w) ? (UI_CUSTOM_W - span) / 2 : (view_x0 - scroll);

    fb_draw_text(fb, 3, 124, "IN", t->muted, 1);
    if (x > 15) fb_hline(fb, 15, 128, x - 15, wire_main);

    if (st->has_add0) {
        draw_add_tile(fb, x, 110, add_w, 36, st->chain_focus == UI_CF_ADD0, t);
        fb_hline(fb, x + add_w, 128, 4, wire_main);
        x += add_w + 4;
    }

    for (int i = 0; i < npre; i++) {
        int bx = x + i * (tw + gap);
        if (i + 1 < npre) fb_hline(fb, bx + tw, 128, gap, wire_main);
        draw_block_tile(fb, bx, 107, tw, th, pre_idx[i], false, st, t);
    }
    if (npre > 0) {
        int pre_end = x + (npre - 1) * (tw + gap) + tw;
        fb_hline(fb, pre_end, 128, 6, wire_main);
        x = pre_end + 6;
    }

    /* Selectable SPL node */
    int spl_x = x;
    int split_x = spl_x + spl_w + fork_gap / 2;
    int par_x0  = split_x + fork_gap;
    int par_end = par_x0 + npar * tw + (npar - 1) * par_gap;
    int mix_x   = par_end + fork_gap;

    fb_hline(fb, spl_x + spl_w, 128, split_x - (spl_x + spl_w), wire_main);
    fb_vline(fb, split_x, 96, 64, wire_main);
    fb_hline(fb, split_x, 96, par_x0 - split_x, wire_a);
    fb_hline(fb, split_x, 159, par_x0 - split_x, wire_b);

    {
        bool spl_sel = (st->chain_focus == UI_CF_SPLIT);
        bool gh = (cur_style == UI_CSTYLE_GHIBLI);
        bool solid = gh && st->split_active;
        uint16_t ink2 = (t->is_light && t->is_mono) ? t->surface : (t->is_light ? 0xFFFF : t->bg);
        fb_card_box(fb, spl_x, 113, spl_w, 30, gh ? 2 : 4,
                    solid ? st->split_block.color : (st->split_active ? st->split_block.bg : t->surface),
                    solid ? t->bg : (st->split_active ? st->split_block.color : t->dim), 1);
        fb_draw_text_centered(fb, spl_x + spl_w / 2, 87, "SPL",
                              st->split_active ? (solid ? ink2 : t->text) : t->dim, 1);
        if (spl_sel) {
            fb_draw_rrect(fb, spl_x - 2, 111, spl_w + 4, 34, gh ? 2 : 5, solid ? t->text : t->accent, 2);
        }
    }

    /* Row A (top) */
    if (na == 0) {
        fb_hline(fb, par_x0, 96, mix_x - par_x0, wire_a);
    } else {
        for (int i = 0; i < na; i++) {
            int bx = par_x0 + i * (tw + par_gap);
            if (i + 1 < na) fb_hline(fb, bx + tw, 96, par_gap, wire_a);
            draw_block_tile(fb, bx, 75, tw, th, rowa_idx[i], dim_a, st, t);
        }
        int end_a = par_x0 + (na - 1) * (tw + par_gap) + tw;
        fb_hline(fb, end_a, 96, mix_x - end_a, wire_a);
    }

    /* Row B (bottom) */
    if (nb == 0) {
        fb_hline(fb, par_x0, 159, mix_x - par_x0, wire_b);
    } else {
        for (int i = 0; i < nb; i++) {
            int bx = par_x0 + i * (tw + par_gap);
            if (i + 1 < nb) fb_hline(fb, bx + tw, 159, par_gap, wire_b);
            draw_block_tile(fb, bx, 138, tw, th, rowb_idx[i], dim_b, st, t);
        }
        int end_b = par_x0 + (nb - 1) * (tw + par_gap) + tw;
        fb_hline(fb, end_b, 159, mix_x - end_b, wire_b);
    }

    /* Mix merge & 3x3 accent node */
    fb_vline(fb, mix_x, 96, 64, wire_main);
    fb_fill_rect(fb, mix_x - 1, 89, 3, 3, t->accent);

    int post_end = mix_x;
    if (npost > 0) {
        int post_x0 = mix_x + fork_gap;
        fb_hline(fb, mix_x, 128, post_x0 - mix_x, wire_main);
        for (int i = 0; i < npost; i++) {
            int bx = post_x0 + i * (tw + gap);
            if (i + 1 < npost) fb_hline(fb, bx + tw, 128, gap, wire_main);
            draw_block_tile(fb, bx, 107, tw, th, post_idx[i], false, st, t);
        }
        post_end = post_x0 + (npost - 1) * (tw + gap) + tw;
    }
    if (st->has_add) {
        fb_hline(fb, post_end, 128, 4, wire_main);
        post_end += 4;
        draw_add_tile(fb, post_end, 110, add_w, 36, st->chain_focus == UI_CF_ADD, t);
        post_end += add_w;
    }
    int out_w = (314 - post_end >= 24) ? 7 : 3;
    fb_hline(fb, post_end, 128, out_w, wire_main);
    if (post_end + out_w + 19 <= 318)
        fb_draw_text(fb, post_end + out_w + 1, 124, "OUT", t->muted, 1);

    if (span > view_w) draw_scroll_hints(fb, scroll, span - view_w, 128, t);
}

UI_CUSTOM_FN static void draw_inspector_msg(uint16_t *fb, const ui_custom_theme_t *t, uint16_t stripe_col,
                                            const char *title, const char *badge, const char *desc)
{
    (void)desc;
    fb_fill_rect(fb, 7, 204, 3, 24, stripe_col);
    int st_w = fb_measure_aa(badge, &font_small) + 12;
    if (st_w < 30) st_w = 30;
    int st_x = UI_CUSTOM_W - 14 - st_w;
    fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(200, 32, &font_small), title, t->text, &font_small, st_x - 22);
    fb_fill_rrect(fb, st_x, 208, st_w, 16, 3, t->surface2);
    fb_draw_rrect(fb, st_x, 208, st_w, 16, 3, stripe_col, 1);
    fb_draw_aa_centered(fb, st_x + st_w / 2, fb_aa_vcenter_y(208, 16, &font_small), badge, stripe_col, &font_small);
}

UI_CUSTOM_FN static void draw_inspector_block(uint16_t *fb, const ui_custom_home_state_t *st,
                                              const ui_custom_theme_t *t, const ui_custom_block_t *sel,
                                              bool is_split)
{
    (void)is_split;
    char buf[40];
    fb_fill_rect(fb, 7, 204, 3, 24, sel->active ? sel->color : t->dim);

    const char *st_txt = sel->active ? "ON" : "BYPASS";
    char move_badge[12];
    if (st->moving_block && st->move_total > 0u) {
        char *mo = c_put(move_badge, "POS ");
        mo = c_put_u(mo, st->move_pos);
        *mo++ = '/';
        c_put_u(mo, st->move_total);
        st_txt = move_badge;
    }
    int st_w = fb_measure_aa(st_txt, &font_small) + 12;
    if (st_w < 32) st_w = 32;
    int st_x = UI_CUSTOM_W - 14 - st_w;

    char *o = buf;
    if (st->moving_block) o = c_put(o, "MOVING ");
    o = c_put(o, sel->name);
    if (!st->moving_block && sel->model[0]) {
        o = c_put(o, "  ");
        c_put(o, sel->model);
    }
    fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(200, 32, &font_small), buf,
                   st->moving_block ? t->accent : t->text, &font_small, st_x - 22);

    if (st->moving_block || sel->active) {
        fb_fill_rrect(fb, st_x, 208, st_w, 16, 3, st->moving_block ? t->surface2 : sel->bg);
        fb_draw_rrect(fb, st_x, 208, st_w, 16, 3, st->moving_block ? t->accent : sel->color, 1);
        fb_draw_aa_centered(fb, st_x + st_w / 2, fb_aa_vcenter_y(208, 16, &font_small), st_txt,
                            st->moving_block ? t->accent : sel->color, &font_small);
    } else {
        fb_draw_aa_centered(fb, st_x + st_w / 2, fb_aa_vcenter_y(208, 16, &font_small), st_txt, t->dim, &font_small);
    }
}

UI_CUSTOM_COLD void ui_render_chain_view(uint16_t *fb, const ui_custom_home_state_t *st,
                                         const ui_custom_theme_t *t)
{
    char buf[36];
    uint16_t ink_on_acc = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
    ui_style_backdrop(fb, t);

    /* 1. Top Bar (y = 0..29, h = 30): [<< / ≡] FREE/FIX/SPLIT   DSP XX%   BT USB BAT% */
    draw_top_bar_frame(fb, t);

    bool gh = (cur_style == UI_CSTYLE_GHIBLI);
    int lx = 8;
    if (st->has_menu_icon) {
        bool mfoc = (st->chain_focus == UI_CF_MENU);
        if (st->is_perf_mode) {
            fb_card_box(fb, 4, 5, 26, 19, gh ? 2 : 3, mfoc ? t->accent : t->surface2,
                        mfoc ? t->text : t->border, mfoc ? 2 : 1);
            fb_draw_aa_centered(fb, 17, fb_aa_vcenter_y(5, 19, &font_small), "<<",
                                mfoc ? ink_on_acc : t->accent, &font_small);
            lx = 35;
        } else {
            fb_card_box(fb, 6, 5, 22, 19, gh ? 2 : 3, t->accent, mfoc ? t->text : t->bg, mfoc ? 2 : 1);
            fb_fill_rect(fb, 12, 9, 10, 2, ink_on_acc);
            fb_fill_rect(fb, 12, 13, 10, 2, ink_on_acc);
            fb_fill_rect(fb, 12, 17, 10, 2, ink_on_acc);
            lx = 33;
        }
    }

    const char *mstr = st->split_view ? "SPLIT" : (st->free_chain ? "FREE" : "FIX");
    fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 29, &font_small), mstr, t->accent, &font_small);

    if (cur_style != UI_CSTYLE_STOCK) draw_dsp_text(fb, 0, st->dsp_load, t, true);
    draw_top_status_right(fb, st, t, ink_on_acc, cur_style != UI_CSTYLE_BRUTAL);

    /* 2. Preset Row (y = 34..62, h = 28): [NUM]  NAME*   [S1]  [GEAR] */
    {
        int rx = 8;
        int br = (cur_style == UI_CSTYLE_BRUTAL) ? 0
               : (gh ? 2 : (cur_style == UI_CSTYLE_SOFT || cur_style == UI_CSTYLE_GLASS ? 6 : 4));
        if (st->preset_num > 0) c_put_pad2(buf, st->preset_num);
        else c_put(buf, "--");
        int num_w = (st->preset_num >= 100u) ? 46 : 38;
        fb_card_box(fb, rx, 34, num_w, 26, br, st->preset_pending ? t->amber : t->surface,
                    st->chain_focus == UI_CF_PRESET ? t->accent : t->border, 1);
        fb_draw_aa_centered(fb, rx + num_w / 2, fb_aa_vcenter_y(34, 26, &font_title), buf,
                            st->preset_pending ? ink_on_acc : t->accent, &font_title);
        if (st->chain_focus == UI_CF_PRESET)
            fb_draw_rrect(fb, rx - 1, 33, num_w + 2, 28, br, t->accent, 2);
        rx += num_w + 8;

        int right_x = UI_CUSTOM_W - 8;
        int gx = -1, sx = -1;
        if (st->has_preset_page) {
            right_x -= 20;
            gx = right_x;
            right_x -= 6;
        }
        if (st->show_scenes) {
            right_x -= 85; /* 4 * 19 + 3 * 3 */
            sx = right_x;
            right_x -= 6;
        }

        int nm_max = right_x - rx;
        if (nm_max > 24) {
            bool stock = cur_style == UI_CSTYLE_STOCK;
            const char *name = stock ? st->stock_name : st->short_name;
            char *o = c_put(buf, name[0] ? name : stock ? "No preset" : "NO PRESET");
            if (st->preset_edited && (!stock || !st->stock_edited_word)) c_put(o, "*");
            const struct lcd_font *nf = (fb_measure_aa(buf, &font_title) <= nm_max - 8) ? &font_title : &font_body;
            fb_draw_aa_max(fb, rx + 4, fb_aa_vcenter_y(34, 26, nf), buf, t->text, nf, nm_max - 8);
            if (st->chain_focus == UI_CF_PRESET_NAME)
                fb_draw_rrect(fb, rx, 33, nm_max, 28, br, t->accent, 2);
        }

        if (sx >= 0) {
            static const char *const UI_CUSTOM_RO sc_short[4] = { "S1", "S2", "S3", "S4" };
            bool sfoc  = (st->chain_focus == UI_CF_SCENE);
            bool spick = (st->chain_focus == UI_CF_SCENE_PICK);
            for (int i = 0; i < 4; i++) {
                int bx = sx + i * 22;
                bool act = ((int)st->active_scene == i);
                fb_card_box(fb, bx, 36, 19, 22, br, act ? (spick ? t->accent : t->amber_dark) : t->surface,
                            act ? (spick ? t->text : t->amber) : t->border, 1);
                fb_draw_aa_centered(fb, bx + 9, fb_aa_vcenter_y(36, 22, &font_small),
                                    sc_short[i], act ? (spick ? ink_on_acc : t->amber) : t->dim, &font_small);
            }
            if (sfoc || spick)
                fb_draw_rrect(fb, sx - 2, 34, 89, 26, br, spick ? t->text : t->accent, 2);
        }

        if (gx >= 0)
            draw_perf_gear_btn(fb, gx, 37, st->chain_focus == UI_CF_GEAR, t);
    }

    /* 3. Routing Canvas */
    if (st->free_chain && st->has_split)
        render_free_split_routing(fb, st, t);
    else
        render_fixed_or_linear_routing(fb, st, t);

    /* 4. Compact Single-Row Inspector Bar (y = 200..232, h = 32) */
    fb_card_box(fb, 6, 200, UI_CUSTOM_W - 12, 32, 5, t->surface,
                (st->chain_focus != UI_CF_BLOCK || st->moving_block) ? t->accent : t->border, 1);

    if (st->chain_focus == UI_CF_PRESET) {
        char *o = c_put(buf, "PRESET ");
        if (st->preset_num > 0) o = c_put_pad2(o, st->preset_num);
        else o = c_put(o, "--");
        draw_inspector_msg(fb, t, t->accent, buf, "LIST", "");
    } else if (st->chain_focus == UI_CF_PRESET_NAME || st->chain_focus == UI_CF_GEAR) {
        draw_inspector_msg(fb, t, t->accent, "PRESET SETTINGS", "OPT", "");
    } else if (st->chain_focus == UI_CF_SCENE || st->chain_focus == UI_CF_SCENE_PICK) {
        char *o = c_put(buf, "SCENE ");
        *o++ = (char)('1' + (st->active_scene & 3u));
        *o = '\0';
        bool spick = (st->chain_focus == UI_CF_SCENE_PICK);
        draw_inspector_msg(fb, t, t->amber, buf, spick ? "TURN" : "PICK", "");
    } else if (st->chain_focus == UI_CF_MENU) {
        draw_inspector_msg(fb, t, t->accent,
                           st->is_perf_mode ? "BACK TO PERFORMANCE" : "QUICK MENU",
                           st->is_perf_mode ? "PERF" : "MENU", "");
    } else if (st->chain_focus == UI_CF_ADD0 || st->chain_focus == UI_CF_ADD ||
               st->chain_focus == UI_CF_ADDA || st->chain_focus == UI_CF_ADDB) {
        draw_inspector_msg(fb, t, t->accent, "ADD BLOCK", "ADD +", "");
    } else if (st->chain_focus == UI_CF_BACK) {
        draw_inspector_msg(fb, t, t->accent, "EXIT SPLIT VIEW", "BACK", "");
    } else if (st->chain_focus == UI_CF_SPLIT && st->has_split) {
        draw_inspector_block(fb, st, t, &st->split_block, true);
    } else if (st->block_count > 0) {
        int sidx = (st->selected_block >= 0 && st->selected_block < st->block_count)
                 ? st->selected_block : 0;
        draw_inspector_block(fb, st, t, &st->blocks[sidx], false);
    } else {
        draw_inspector_msg(fb, t, t->dim, "EMPTY CHAIN", "---", "");
    }

    /* Modal & transient overlays */
    if (st->menu_open) ui_draw_floating_menu(fb, st, t);
    if (st->hold_pct > 0) ui_draw_hold_overlay(fb, st, t);
    if (st->popup_text[0]) ui_draw_popup_toast(fb, st, t);
    if (cur_style == UI_CSTYLE_GHIBLI && !t->is_light) fb_scanlines(fb);
}

/* ---- RGB565 Modal & Transient Overlays (pure integer arithmetic, zero heap) -------------------- */
UI_CUSTOM_COLD void ui_draw_floating_menu(uint16_t *fb, const ui_custom_home_state_t *st,
                                          const ui_custom_theme_t *t)
{
    static const char *const UI_CUSTOM_RO items[UI_CUSTOM_MENU_ITEMS] = {
        "SYSTEM SETTINGS", "PRESET OPTIONS", "SAVE PRESET", "HOME VIEW",
        "TUNER", "LOOPER", "DRUM MACHINE", "MIXER & OUT", "GLOBAL EQ"
    };
    fb_dim_screen(fb, t->is_light);

    const int mx = 32, my = 10, mw = 256, mh = 220;
    fb_card_box(fb, mx, my, mw, mh, 6, t->surface, t->accent, 2);

    fb_draw_aa(fb, mx + 10, fb_aa_vcenter_y(my + 2, 20, &font_small), "QUICK MENU", t->accent, &font_small);
    const char *hw = st->is_tiny_stomp ? "TINY" : "DUAL";
    fb_card_box(fb, mx + mw - 50, my + 4, 40, 16, 3, t->surface2, t->border, 1);
    fb_draw_aa_centered(fb, mx + mw - 30, fb_aa_vcenter_y(my + 4, 16, &font_small), hw, t->muted, &font_small);
    fb_hline(fb, mx + 6, my + 23, mw - 12, t->border);

    for (int i = 0; i < UI_CUSTOM_MENU_ITEMS; i++) {
        int rx = mx + 8;
        int ry = (i < 4) ? (my + 26 + i * 18) : (my + 32 + i * 18);
        int rw = mw - 16;
        int rh = 17;
        bool sel = ((int)st->menu_idx == i);

        if (i == 4) fb_hline(fb, mx + 12, ry - 3, mw - 24, t->border);

        if (sel) {
            fb_card_box(fb, rx, ry, rw, rh, 4, t->surface2, t->accent, 1);
            fb_fill_rect(fb, rx + 1, ry + 3, 2, rh - 6, t->accent);
        }
        fb_draw_aa(fb, rx + 8, fb_aa_vcenter_y(ry, rh, &font_small), items[i],
                   sel ? t->text : t->muted, &font_small);

        const char *pill = st->menu_pills[i];
        if (pill[0]) {
            int pw = fb_measure_aa(pill, &font_small);
            int px = rx + rw - pw - 8;
            fb_draw_aa(fb, px, fb_aa_vcenter_y(ry, rh, &font_small),
                       pill, sel ? t->accent : t->dim, &font_small);
        }
    }

    fb_hline(fb, mx + 6, my + mh - 19, mw - 12, t->border);
    fb_draw_aa_centered(fb, mx + mw / 2, fb_aa_vcenter_y(my + mh - 18, 17, &font_small),
                        st->is_tiny_stomp ? "[ENC] NAV  [CLK] OK  [HOLD] BACK"
                                          : "[ENC] NAV  [CLK] OK  [HOME] BACK",
                        t->muted, &font_small);
}

UI_CUSTOM_COLD void ui_draw_popup_toast(uint16_t *fb, const ui_custom_home_state_t *st,
                                        const ui_custom_theme_t *t)
{
    if (!st->popup_text[0]) return;
    fb_dim_screen(fb, t->is_light);
    uint16_t border_col = t->accent;
    switch (st->popup_level) {
    case UI_CTOAST_GREEN: border_col = t->green; break;
    case UI_CTOAST_AMBER: border_col = t->amber; break;
    case UI_CTOAST_RED:   border_col = t->red;   break;
    case UI_CTOAST_MUTED: border_col = t->muted; break;
    default:              border_col = t->accent; break;
    }

    int pw = fb_measure_aa(st->popup_text, &font_small) + 24;
    if (pw > UI_CUSTOM_W - 16) pw = UI_CUSTOM_W - 16;
    int ph = 22;
    int px = (UI_CUSTOM_W - pw) / 2;
    int py = 34;

    fb_fill_rrect(fb, px, py, pw, ph, 4, t->surface2);
    fb_draw_rrect(fb, px, py, pw, ph, 4, border_col, 1);
    fb_fill_rect(fb, px + 6, py + 9, 4, 4, border_col);
    fb_draw_aa_max(fb, px + 14, fb_aa_vcenter_y(py, ph, &font_small),
                   st->popup_text, t->text, &font_small, pw - 18);
}

UI_CUSTOM_COLD void ui_draw_hold_overlay(uint16_t *fb, const ui_custom_home_state_t *st,
                                         const ui_custom_theme_t *t)
{
    if (st->hold_pct == 0) return;
    const int ow = 184, oh = 46;
    const int ox = (UI_CUSTOM_W - ow) / 2;
    const int oy = (UI_CUSTOM_H - oh) / 2;
    const char *lbl = st->hold_label[0] ? st->hold_label : "HOLD: BACK";

    fb_fill_rrect(fb, ox, oy, ow, oh, 6, t->surface2);
    fb_draw_rrect(fb, ox, oy, ow, oh, 6, t->amber, 2);
    fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(oy + 2, 22, &font_small), lbl, t->text, &font_small);

    int bar_w = ow - 32;
    int pct = st->hold_pct > 100u ? 100 : (int)st->hold_pct;
    int fill_w = (bar_w * pct + 50) / 100;
    if (fill_w < 2) fill_w = 2;
    fb_fill_rrect(fb, ox + 16, oy + 28, bar_w, 8, 3, t->bg);
    fb_fill_rrect(fb, ox + 16, oy + 28, fill_w, 8, 3, t->amber);
}

/* Flush only changed 8-line bands through lcd_window / lcd_put so DMA dirty-band tracking on the
 * real ST7789V panel, Unicorn's panel verifier and desktop ui_preview all stay synchronised. */
UI_CUSTOM_FN static uint32_t hash_band(const uint16_t *p)
{
    const uint32_t *w = (const uint32_t *)p;
    uint32_t h = 2166136261u;
    for (int i = 0; i < (LCD_BAND * UI_CUSTOM_W) / 2; i++)
        h = (h ^ w[i]) * 16777619u;
    return h ? h : 1u;
}

UI_CUSTOM_COLD uint16_t *ui_custom_framebuffer(void)
{
    return custom_fb;
}

UI_CUSTOM_COLD void ui_custom_flush(bool force_full)
{
    const int nbands = UI_CUSTOM_H / LCD_BAND;
    for (int b = 0; b < nbands; b++) {
        const uint16_t *src = custom_fb + b * LCD_BAND * UI_CUSTOM_W;
        uint32_t sum = hash_band(src);
        if (force_full || band_sums[b] != sum) {
            band_sums[b] = sum;
            lcd_window(0, b * LCD_BAND, UI_CUSTOM_W, LCD_BAND);
            for (int i = 0; i < LCD_BAND * UI_CUSTOM_W; i++)
                lcd_put(src[i]);
        }
    }
}

UI_CUSTOM_COLD void ui_custom_present(const ui_custom_home_state_t *st, bool force_full)
{
    const ui_custom_theme_t *t = ui_custom_get_theme(st->theme_idx);
    if (st->chain_view)
        ui_render_chain_view(custom_fb, st, t);
    else
        ui_render_performance_home(custom_fb, st, t);
    ui_custom_flush(force_full);
}

UI_CUSTOM_COLD void ui_custom_qsave_present(uint8_t sel, int slot, const char *name, uint8_t theme_idx)
{
    const ui_custom_theme_t *t = ui_custom_get_theme(theme_idx);
    uint16_t *fb = custom_fb;
    uint16_t ink_on_acc = (t->is_light && t->is_mono) ? t->surface
                        : (t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg);
    fb_dim_screen(fb, t->is_light);
    int r = (cur_style == UI_CSTYLE_BRUTAL) ? 0
          : (cur_style == UI_CSTYLE_GHIBLI) ? 2
          : (cur_style == UI_CSTYLE_SOFT || cur_style == UI_CSTYLE_GLASS) ? 12 : 6;
    const int mx = 44, my = 66, mw = 232, mh = 104;
    fb_card_box(fb, mx, my, mw, mh, r, t->surface, t->accent, 2);

    fb_draw_aa_centered(fb, 160, my + 12, "SAVE PRESET", t->accent, &font_small);
    char buf[40];
    if (slot >= 0) {
        char *o = c_put(buf, "Overwrite P");
        o = c_put_pad2(o, (uint32_t)(slot + 1));
        c_put(o, "?");
    } else {
        c_put(buf, "Save current preset?");
    }
    fb_draw_aa_centered(fb, 160, my + 32, buf, t->text, &font_body);
    if (name && name[0])
        fb_draw_aa_centered(fb, 160, my + 50, name, t->muted, &font_small);

    static const char *const lbl[2] = {"YES", "NO"};
    int br = (cur_style == UI_CSTYLE_BRUTAL) ? 0
           : (cur_style == UI_CSTYLE_SOFT || cur_style == UI_CSTYLE_GLASS) ? 10 : 4;
    for (int i = 0; i < 2; i++) {
        int bx = mx + 20 + i * 104, by = my + 68, bw = 88, bh = 24;
        bool act = (sel == (uint8_t)i);
        fb_card_box(fb, bx, by, bw, bh, br, act ? t->accent : t->surface2,
                    act ? t->text : t->border, act ? 2 : 1);
        fb_draw_aa_centered(fb, bx + bw / 2, fb_aa_vcenter_y(by, bh, &font_small),
                            lbl[i], act ? ink_on_acc : t->text, &font_small);
    }
    ui_custom_flush(true);
}

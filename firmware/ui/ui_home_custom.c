/* Pixel-crisp RGB565 software renderer for Performance Home, Chain View and modal overlays.
 * Uses pure integer arithmetic, no heap allocation and no libc calls so it compiles identically
 * under freestanding ARM GCC (-ffreestanding -nostdlib -Werror) and desktop ui_preview. */
#include "ui_home_custom.h"
#include "lcd.h"
#include "ui_custom_screens.h"

/* ---- 11 RGB565 palettes (7 dark, 3 light, 1 lofi) ------------------------------------------------ */
static const ui_custom_theme_t UI_CUSTOM_RO custom_themes[UI_CTHEME_COUNT] = {
    /* On bg and both surfaces: text 7:1 or more, muted and every state colour 4.5:1, dim (off) 3:1. The accent, the
     * second colour, green and red tell apart; cards show against bg without a heavy border. Ten dark, then ten light. Saved by index ("scheme"). */
    {
        "Obsidian Cyan", false, false,
        UI_RGB565(0x0A, 0x0C, 0x10), UI_RGB565(0x15, 0x19, 0x22),
        UI_RGB565(0x1E, 0x24, 0x33), UI_RGB565(0x2F, 0x38, 0x4C),
        UI_RGB565(0x22, 0xD3, 0xEE), UI_RGB565(0xF5, 0x9E, 0x0B), UI_RGB565(0x3B, 0x27, 0x06),
        UI_RGB565(0xF1, 0xF5, 0xF9), UI_RGB565(0x82, 0x8C, 0xA1), UI_RGB565(0x69, 0x70, 0x7D),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xFB, 0x5F, 0x79)
    },
    {
        "Studio Amber", false, false,
        UI_RGB565(0x0C, 0x0A, 0x09), UI_RGB565(0x1A, 0x16, 0x14),
        UI_RGB565(0x26, 0x20, 0x1C), UI_RGB565(0x3B, 0x31, 0x2B),
        UI_RGB565(0xF5, 0x9E, 0x0B), UI_RGB565(0x38, 0xBD, 0xF8), UI_RGB565(0x0C, 0x2D, 0x42),
        UI_RGB565(0xFA, 0xF8, 0xF5), UI_RGB565(0x9A, 0x8F, 0x86), UI_RGB565(0x74, 0x6C, 0x67),
        UI_RGB565(0x22, 0xC5, 0x5E), UI_RGB565(0xF8, 0x60, 0x60)
    },
    {
        "OLED Mono", false, true,
        UI_RGB565(0x00, 0x00, 0x00), UI_RGB565(0x11, 0x11, 0x11),
        UI_RGB565(0x1D, 0x1D, 0x1D), UI_RGB565(0x3A, 0x3A, 0x3A),
        UI_RGB565(0xFF, 0xFF, 0xFF), UI_RGB565(0xD4, 0xD4, 0xD8), UI_RGB565(0x27, 0x27, 0x2A),
        UI_RGB565(0xFF, 0xFF, 0xFF), UI_RGB565(0x88, 0x88, 0x88), UI_RGB565(0x68, 0x68, 0x68),
        UI_RGB565(0xD4, 0xD4, 0xD8), UI_RGB565(0xFB, 0x5F, 0x79)
    },
    {
        "Emerald Stage", false, false,
        UI_RGB565(0x07, 0x0D, 0x0B), UI_RGB565(0x11, 0x1E, 0x19),
        UI_RGB565(0x19, 0x2B, 0x24), UI_RGB565(0x26, 0x42, 0x37),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xFB, 0xBF, 0x24), UI_RGB565(0x3D, 0x2E, 0x06),
        UI_RGB565(0xEC, 0xFD, 0xF5), UI_RGB565(0x71, 0x95, 0x87), UI_RGB565(0x60, 0x77, 0x6E),
        UI_RGB565(0xB4, 0xE0, 0x45), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        "Midnight Violet", false, false,
        UI_RGB565(0x0B, 0x09, 0x14), UI_RGB565(0x16, 0x12, 0x28),
        UI_RGB565(0x22, 0x1B, 0x3D), UI_RGB565(0x3A, 0x2F, 0x63),
        UI_RGB565(0xC0, 0x84, 0xFC), UI_RGB565(0x38, 0xBD, 0xF8), UI_RGB565(0x0D, 0x29, 0x40),
        UI_RGB565(0xF5, 0xF3, 0xFF), UI_RGB565(0x9C, 0x92, 0xBD), UI_RGB565(0x6F, 0x68, 0x8B),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        "Cozy CRT", false, false,
        UI_RGB565(0x19, 0x17, 0x24), UI_RGB565(0x26, 0x23, 0x3A),
        UI_RGB565(0x31, 0x2E, 0x47), UI_RGB565(0x57, 0x52, 0x6F),
        UI_RGB565(0x9C, 0xCF, 0xD8), UI_RGB565(0xF6, 0xC1, 0x77), UI_RGB565(0x3A, 0x2B, 0x18),
        UI_RGB565(0xFA, 0xF4, 0xED), UI_RGB565(0xB4, 0xB0, 0xCA), UI_RGB565(0x7C, 0x78, 0x90),
        UI_RGB565(0x8B, 0xE9, 0xB5), UI_RGB565(0xF2, 0x7C, 0x9C)
    },
    {
        "Abyssal Gold", false, false,
        UI_RGB565(0x07, 0x0D, 0x17), UI_RGB565(0x0F, 0x1A, 0x2C),
        UI_RGB565(0x17, 0x27, 0x42), UI_RGB565(0x2C, 0x45, 0x70),
        UI_RGB565(0xFA, 0xCC, 0x15), UI_RGB565(0x60, 0xA5, 0xFA), UI_RGB565(0x13, 0x29, 0x4B),
        UI_RGB565(0xF1, 0xF5, 0xF9), UI_RGB565(0x84, 0x9B, 0xBF), UI_RGB565(0x66, 0x78, 0x9A),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        "Tokyo Neon", false, false,
        UI_RGB565(0x09, 0x0B, 0x12), UI_RGB565(0x13, 0x18, 0x26),
        UI_RGB565(0x1D, 0x25, 0x3A), UI_RGB565(0x34, 0x42, 0x64),
        UI_RGB565(0xFF, 0x3D, 0x8B), UI_RGB565(0x22, 0xD3, 0xEE), UI_RGB565(0x0A, 0x2F, 0x3D),
        UI_RGB565(0xF8, 0xFA, 0xFC), UI_RGB565(0x8D, 0x9B, 0xB5), UI_RGB565(0x66, 0x72, 0x8C),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xFF, 0x74, 0x52)
    },
    {
        "Tokyo Night", false, false,
        UI_RGB565(0x16, 0x16, 0x1E), UI_RGB565(0x1F, 0x23, 0x35),
        UI_RGB565(0x29, 0x2E, 0x42), UI_RGB565(0x41, 0x48, 0x68),
        UI_RGB565(0x7A, 0xA2, 0xF7), UI_RGB565(0xE0, 0xAF, 0x68), UI_RGB565(0x3A, 0x2D, 0x1A),
        UI_RGB565(0xC8, 0xD3, 0xF5), UI_RGB565(0x8E, 0x98, 0xC4), UI_RGB565(0x6E, 0x78, 0x9E),
        UI_RGB565(0x9E, 0xCE, 0x6A), UI_RGB565(0xF7, 0x76, 0x8E)
    },
    {
        "Cyber Lime", false, false,
        UI_RGB565(0x0A, 0x0B, 0x08), UI_RGB565(0x16, 0x18, 0x12),
        UI_RGB565(0x22, 0x25, 0x1B), UI_RGB565(0x3A, 0x3F, 0x2D),
        UI_RGB565(0xB8, 0xF2, 0x3A), UI_RGB565(0xFF, 0x9F, 0x43), UI_RGB565(0x3B, 0x24, 0x08),
        UI_RGB565(0xF4, 0xF7, 0xEA), UI_RGB565(0x98, 0xA0, 0x88), UI_RGB565(0x6F, 0x76, 0x5F),
        UI_RGB565(0x2D, 0xD4, 0xBF), UI_RGB565(0xFF, 0x6B, 0x7D)
    },
    {
        "Daylight Pure", true, false,
        UI_RGB565(0xE8, 0xED, 0xF4), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xDC, 0xE4, 0xEE), UI_RGB565(0xA9, 0xB6, 0xC8),
        UI_RGB565(0x03, 0x69, 0xA1), UI_RGB565(0xA3, 0x4A, 0x06), UI_RGB565(0xFE, 0xF3, 0xC7),
        UI_RGB565(0x0F, 0x17, 0x2A), UI_RGB565(0x47, 0x55, 0x69), UI_RGB565(0x6D, 0x7A, 0x8F),
        UI_RGB565(0x14, 0x69, 0x3A), UI_RGB565(0xB8, 0x12, 0x3F)
    },
    {
        "Tweed Paper", true, false,
        UI_RGB565(0xEF, 0xE6, 0xD6), UI_RGB565(0xFC, 0xF9, 0xF2),
        UI_RGB565(0xEA, 0xDF, 0xCB), UI_RGB565(0xC2, 0xB2, 0x98),
        UI_RGB565(0xA0, 0x46, 0x07), UI_RGB565(0x1D, 0x4E, 0x89), UI_RGB565(0xDC, 0xE6, 0xF4),
        UI_RGB565(0x29, 0x1F, 0x16), UI_RGB565(0x68, 0x58, 0x48), UI_RGB565(0x85, 0x75, 0x5F),
        UI_RGB565(0x14, 0x69, 0x2F), UI_RGB565(0xA8, 0x10, 0x3C)
    },
    {
        "E-Ink Mono", true, true,
        UI_RGB565(0xE9, 0xE9, 0xEB), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xDE, 0xDE, 0xE2), UI_RGB565(0xA6, 0xA6, 0xAE),
        UI_RGB565(0x09, 0x09, 0x0B), UI_RGB565(0x27, 0x27, 0x2A), UI_RGB565(0xE4, 0xE4, 0xE7),
        UI_RGB565(0x09, 0x09, 0x0B), UI_RGB565(0x52, 0x52, 0x5B), UI_RGB565(0x74, 0x74, 0x7E),
        UI_RGB565(0x18, 0x18, 0x1B), UI_RGB565(0xB9, 0x1C, 0x1C)
    },
    {
        "Studio Mint", true, false,
        UI_RGB565(0xDD, 0xF0, 0xE8), UI_RGB565(0xF7, 0xFD, 0xFA),
        UI_RGB565(0xCF, 0xE6, 0xDC), UI_RGB565(0x94, 0xBD, 0xAC),
        UI_RGB565(0x0B, 0x6B, 0x57), UI_RGB565(0x8A, 0x4B, 0x08), UI_RGB565(0xFB, 0xEB, 0xCB),
        UI_RGB565(0x0C, 0x24, 0x1D), UI_RGB565(0x3F, 0x5F, 0x54), UI_RGB565(0x62, 0x87, 0x7A),
        UI_RGB565(0x3F, 0x62, 0x12), UI_RGB565(0xB0, 0x10, 0x41)
    },
    {
        "Lavender Mist", true, false,
        UI_RGB565(0xE9, 0xE5, 0xF5), UI_RGB565(0xFB, 0xFA, 0xFF),
        UI_RGB565(0xDC, 0xD5, 0xEE), UI_RGB565(0xB1, 0xA5, 0xD0),
        UI_RGB565(0x6A, 0x35, 0xC9), UI_RGB565(0x97, 0x49, 0x08), UI_RGB565(0xFB, 0xEA, 0xD0),
        UI_RGB565(0x1E, 0x16, 0x33), UI_RGB565(0x54, 0x4A, 0x6E), UI_RGB565(0x7D, 0x72, 0x98),
        UI_RGB565(0x17, 0x66, 0x3A), UI_RGB565(0xB5, 0x12, 0x3F)
    },
    {
        "Rose Quartz", true, false,
        UI_RGB565(0xF6, 0xE4, 0xE6), UI_RGB565(0xFF, 0xF8, 0xF8),
        UI_RGB565(0xF0, 0xD6, 0xDA), UI_RGB565(0xCF, 0xA6, 0xAE),
        UI_RGB565(0xB0, 0x1B, 0x5C), UI_RGB565(0x1F, 0x56, 0x73), UI_RGB565(0xD5, 0xE8, 0xF2),
        UI_RGB565(0x2E, 0x12, 0x19), UI_RGB565(0x6B, 0x46, 0x50), UI_RGB565(0x95, 0x70, 0x7A),
        UI_RGB565(0x1B, 0x66, 0x3A), UI_RGB565(0xB3, 0x26, 0x0B)
    },
    {
        "Porcelain", true, false,
        UI_RGB565(0xEC, 0xEB, 0xE6), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xDE, 0xE3, 0xEE), UI_RGB565(0xA9, 0xB4, 0xCC),
        UI_RGB565(0x1D, 0x46, 0xC2), UI_RGB565(0xA3, 0x4A, 0x06), UI_RGB565(0xFD, 0xEB, 0xD0),
        UI_RGB565(0x10, 0x19, 0x35), UI_RGB565(0x46, 0x50, 0x70), UI_RGB565(0x6F, 0x7A, 0x98),
        UI_RGB565(0x14, 0x69, 0x3A), UI_RGB565(0xB8, 0x12, 0x3F)
    },
    {
        "Solarized Light", true, false,
        UI_RGB565(0xF1, 0xEA, 0xD6), UI_RGB565(0xFD, 0xF6, 0xE3),
        UI_RGB565(0xE6, 0xDF, 0xC8), UI_RGB565(0xBD, 0xB6, 0x9C),
        UI_RGB565(0x0C, 0x6A, 0x73), UI_RGB565(0x9A, 0x4A, 0x0A), UI_RGB565(0xF7, 0xE3, 0xBE),
        UI_RGB565(0x07, 0x36, 0x42), UI_RGB565(0x4A, 0x61, 0x6A), UI_RGB565(0x72, 0x7D, 0x82),
        UI_RGB565(0x56, 0x66, 0x00), UI_RGB565(0xA8, 0x18, 0x4E)
    },
    {
        "Braun Lab", true, false,
        UI_RGB565(0xDE, 0xDE, 0xDA), UI_RGB565(0xF6, 0xF6, 0xF3),
        UI_RGB565(0xD0, 0xD0, 0xCB), UI_RGB565(0xA3, 0xA3, 0x9D),
        UI_RGB565(0xA3, 0x33, 0x05), UI_RGB565(0x1B, 0x5A, 0x8C), UI_RGB565(0xD3, 0xE3, 0xF0),
        UI_RGB565(0x1A, 0x1A, 0x18), UI_RGB565(0x4C, 0x4C, 0x48), UI_RGB565(0x71, 0x71, 0x6C),
        UI_RGB565(0x1F, 0x63, 0x36), UI_RGB565(0xA6, 0x0F, 0x45)
    },
    {
        "Retro LCD", true, true,
        UI_RGB565(0xB9, 0xC5, 0x96), UI_RGB565(0xCC, 0xD7, 0xA9),
        UI_RGB565(0xA9, 0xB6, 0x83), UI_RGB565(0x7F, 0x8C, 0x5E),
        UI_RGB565(0x1D, 0x2B, 0x12), UI_RGB565(0x2F, 0x3F, 0x1E), UI_RGB565(0xC2, 0xCD, 0x9E),
        UI_RGB565(0x12, 0x1C, 0x0A), UI_RGB565(0x36, 0x44, 0x2A), UI_RGB565(0x55, 0x62, 0x3D),
        UI_RGB565(0x24, 0x40, 0x1A), UI_RGB565(0x7A, 0x15, 0x12)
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

static const uint16_t UI_CUSTOM_RO ic12_play[2][12] = {    /* the drums, the looper */
    {0x801, 0x402, 0x204, 0x1F8, 0x606, 0x801, 0xE07, 0x9F9, 0x801, 0x801, 0x606, 0x1F8},
    {0x020, 0x030, 0x3F8, 0x430, 0x822, 0x801, 0x801, 0x441, 0x0C2, 0x1FC, 0x0C0, 0x040}
};

const char *ui_case(const char *s)
{
    static char buf[4][64];
    static uint8_t turn;
    static const char *const UI_CUSTOM_RO keep[] = {"DSP", "BPM", "MIDI", "USB", "EQ", "IR", "NAM", "FS1", "FS2", "OD", "A", "B", "CC"};
    if (cur_style < UI_CSTYLE_BRUTAL) return s;
    for (const char *q = s; *q; q++) if (*q >= 'a' && *q <= 'z') return s;
    char *o = buf[turn++ & 3], *d = o;
    bool start = true;                                     /* (a sentence: at the start, after two spaces) */
    while (*s && d < o + 63) {
        int n = 0;
        while ((s[n] >= 'A' && s[n] <= 'Z') || (s[n] >= '0' && s[n] <= '9')) n++;
        if (!n) { start = start || (*s == ' ' && s[1] == ' '); *d++ = *s++; continue; }
        bool k = false;
        for (unsigned i = 0; i < sizeof(keep) / sizeof(keep[0]) && !k; i++) {
            int c = 0;
            while (keep[i][c] && c < n && keep[i][c] == s[c]) c++;
            k = !keep[i][c] && c == n;
        }
        for (int i = 0; i < n && d < o + 63; i++)
            *d++ = k || (start && !i) || s[i] < 'A' ? s[i] : (char)(s[i] + 32);
        start = false;
        s += n;
    }
    *d = 0;
    return o;
}

/* ---- Off-screen RGB565 backbuffer in SDRAM (supports in-place integer dimming) ----------------- */
static uint16_t custom_fb[UI_CUSTOM_W * UI_CUSTOM_H] UI_CUSTOM_SDRAM;
typedef uint32_t __attribute__((may_alias)) px2_t;          /* two pixels at once */

/* ---- Only what changed is drawn ----------------------------------------------------------------------------------
 * The main loop gets what the audio leaves (about 20 % of the CPU with a heavy preset), so a whole screen for every
 * change is slow. Every frame is rendered twice (ui_custom_pass): the first time dry, where everything that writes
 * pixels only notes what it would do in the 8-line bands it touches (band_now); then for real, but only in the bands
 * whose notes differ from what they show (draw_mask). So whatever writes into the framebuffer must start with FB_GATE
 * and skip the lines that are not ROW_ON, and a render function must do the same when it is called twice.
 * With UI_CUSTOM_CHECK (the desktop preview) every frame is compared with one drawn in full. */
#define NBANDS    (UI_CUSTOM_H / LCD_BAND)
#define ALL_BANDS ((1u << NBANDS) - 1u)
static uint32_t band_now[NBANDS] UI_CUSTOM_OCRAM, band_drawn[NBANDS] UI_CUSTOM_OCRAM;
static uint32_t draw_mask = ALL_BANDS;
static bool dry, bands_stale = true;                       /* stale: something else drew into the framebuffer */

static inline uint32_t mix(uint32_t h, uint32_t v) { h = (h ^ v) * 0x9E3779B1u; return h ^ (h >> 15); }
static inline uint32_t mix_xy(uint32_t h, int a, int b) { return mix(h, (uint32_t)a ^ (uint32_t)b << 16); }
UI_CUSTOM_FAST static uint32_t mix_box(uint32_t kind, int x, int y, int w, int h, uint32_t c)
{
    return mix(mix_xy(mix_xy(kind, x, y), w, h), c);
}
UI_CUSTOM_FN static uint32_t mix_str(uint32_t h, const char *s)
{
    while (*s) h = mix(h, (uint8_t)*s++);
    return h;
}
/* lines y .. y + h - 1: the bands they are in */
UI_CUSTOM_FAST static uint32_t bands_of(int y, int h)
{
    int e = y + h - 1;
    if (y < 0) y = 0;
    if (e > UI_CUSTOM_H - 1) e = UI_CUSTOM_H - 1;
    if (y > e) return 0;
    return ((2u << (e / LCD_BAND)) - 1u) & ~((1u << (y / LCD_BAND)) - 1u);
}
UI_CUSTOM_FAST static void fb_note(uint32_t bands, uint32_t key)
{
    for (int b = 0; bands; b++, bands >>= 1)
        if (bands & 1u) band_now[b] = mix(band_now[b], key);
}
#define FB_GATE(y, h, key) do { uint32_t bands_ = bands_of(y, h); \
                                if (dry) { fb_note(bands_, key); return; } \
                                if (!(bands_ & draw_mask)) return; } while (0)
#define ROW_ON(y) ((draw_mask >> ((unsigned)(y) / LCD_BAND)) & 1u)

static inline __attribute__((always_inline)) uint16_t mix565(uint16_t dst, uint16_t src, int alpha256)
{
    int dr = (dst >> 11) & 31, dg = (dst >> 5) & 63, db = dst & 31;
    int sr = (src >> 11) & 31, sg = (src >> 5) & 63, sb = src & 31;
    int r = dr + (((sr - dr) * alpha256) >> 8);
    int g = dg + (((sg - dg) * alpha256) >> 8);
    int b = db + (((sb - db) * alpha256) >> 8);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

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
    if ((unsigned)x >= UI_CUSTOM_W || (unsigned)y >= UI_CUSTOM_H) return;
    FB_GATE(y, 1, mix(mix_xy(1u, x, y), c));
    fb[y * UI_CUSTOM_W + x] = c;
}

UI_CUSTOM_FAST void fb_fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
    int x1 = x < 0 ? 0 : x;
    int y1 = y < 0 ? 0 : y;
    int x2 = x + w > UI_CUSTOM_W ? UI_CUSTOM_W : x + w;
    int y2 = y + h > UI_CUSTOM_H ? UI_CUSTOM_H : y + h;
    if (x1 >= x2 || y1 >= y2) return;
    FB_GATE(y1, y2 - y1, mix_box(2u, x1, y1, x2, y2, c));
    const uint32_t cc = c | (uint32_t)c << 16;
    for (int py = y1; py < y2; py++) {
        if (!ROW_ON(py)) continue;
        uint16_t *p = fb + py * UI_CUSTOM_W + x1;
        int n = x2 - x1;
        if ((uintptr_t)p & 2u) { *p++ = c; n--; }
        px2_t *q = (px2_t *)(void *)p;
        for (; n >= 8; n -= 8, q += 4) { q[0] = cc; q[1] = cc; q[2] = cc; q[3] = cc; }
        for (; n >= 2; n -= 2) *q++ = cc;
        if (n) *(uint16_t *)(void *)q = c;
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
UI_CUSTOM_FAST void fb_fill_rrect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c)
{
    if (w <= 0 || h <= 0) return;
    FB_GATE(y, h, mix(mix_box(3u, x, y, w, h, c), (uint32_t)r));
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
    FB_GATE(y, h, mix_xy(mix_box(4u, x, y, w, h, c), r, thick));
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
        fb_glass_panel(fb, x, y, w, h, gr, fill, thick >= 2 ? 190 : fill == edge ? 240 : 168, true, thick >= 2, edge);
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
    FB_GATE(y, 7 * scale, mix_str(mix_box(5u, x, y, scale, max_px, c), s));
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

extern const uint8_t font_huff[3][128];                      /* the fonts' packing: tools/fontpack.py */
struct font_bits { const uint8_t *p; uint32_t acc; int n; };
static inline int font_token(struct font_bits *b, int code)
{
    if (b->n < 7) { b->acc |= (uint32_t)*b->p++ << b->n; b->n += 8; }
    int e = font_huff[code][b->acc & 127u];
    b->acc >>= e >> 4;
    b->n -= e >> 4;
    return e & 15;
}

UI_CUSTOM_FAST void fb_draw_aa_max(uint16_t *fb, int x, int y, const char *s,
                                   uint16_t fg, const struct lcd_font *f, int max_px)
{
    if (!s || !f) return;
    FB_GATE(y, f->height, mix_str(mix_box(6u, x, y, f->height, max_px, fg), s));   /* (no two fonts are as high) */
    int pen = x;
    int fr = (fg >> 11) & 31, fgc = (fg >> 5) & 63, fb_c = fg & 31;
    for (; *s; s++) {
        char ch = *s;
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        const struct lcd_glyph *g = &f->g[ch - 0x20];
        if (max_px > 0 && (pen - x + (int)g->adv) > max_px) break;
        struct font_bits b = {f->px + g->off, 0, 0};
        int run = 0, a = 0;
        for (int gx = 0; gx < (int)g->w; gx++) {             /* (column by column) */
            int px = pen + (int)g->x0 + gx;
            for (int gy = 0; gy < (int)g->h; gy++) {
                if (!run) {
                    a = font_token(&b, 0);
                    run = a == 0 ? font_token(&b, 1) + 1 : a == 15 ? font_token(&b, 2) + 1 : 1;
                }
                run--;
                int py = y + (int)g->y0 + gy;
                if (!a || (unsigned)px >= (unsigned)UI_CUSTOM_W || (unsigned)py >= (unsigned)UI_CUSTOM_H || !ROW_ON(py)) continue;
                uint16_t *d = &fb[py * UI_CUSTOM_W + px], bg = *d;
                int br = (bg >> 11) & 31, bgc = (bg >> 5) & 63, bb = bg & 31;
                *d = (uint16_t)(((br + (fr - br) * a / 15) << 11) | ((bgc + (fgc - bgc) * a / 15) << 5) | (bb + (fb_c - bb) * a / 15));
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
    uint32_t k = mix_box(7u, x, y, 0, 0, c);
    for (int r = 0; r < 8; r++) k = mix(k, rows[r]);
    FB_GATE(y, 8, k);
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
    FB_GATE(y, 14, mix_box(8u, x, y, icon_id, 0, c));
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
    FB_GATE(0, UI_CUSTOM_H, 9u);
    for (int y = 1; y < UI_CUSTOM_H; y += 2) {
        if (!ROW_ON(y)) continue;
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
    FB_GATE(0, UI_CUSTOM_H, 10u + is_light);
    const uint16_t slate = UI_RGB565(0x1E, 0x29, 0x3B);
    if (cur_style == UI_CSTYLE_GHIBLI) {
        for (int y = 0; y < UI_CUSTOM_H; y++) {
            if (!ROW_ON(y)) continue;
            uint16_t *row = fb + y * UI_CUSTOM_W;
            for (int x = 0; x < UI_CUSTOM_W; x++) {
                if (((x + y) & 1) == 0) row[x] = is_light ? slate : 0u;
            }
        }
        return;
    }
    const uint32_t s = ((uint32_t)slate | ((uint32_t)slate << 16)) & 0x07E0F81Fu;
    for (int i = 0; i < UI_CUSTOM_W * UI_CUSTOM_H; i++) {
        if (!(i % UI_CUSTOM_W) && !ROW_ON(i / UI_CUSTOM_W)) { i += UI_CUSTOM_W - 1; continue; }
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
static void draw_overlays(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y);
static void draw_top_status_right(uint16_t *fb, const ui_custom_home_state_t *st,
                                  const ui_custom_theme_t *t, bool aa_bat);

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
    txt = ui_case(txt);
    int by = 217, bh = 23;
    if (cur_style >= UI_CSTYLE_BRUTAL && fb_measure_aa(txt, &font_small) > UI_CUSTOM_W - 16) {   /* (a long help: two lines) */
        char l[72];
        int n = 0, cut = 0, w = 0, r = cur_style == UI_CSTYLE_BRUTAL ? 0 : 9;
        for (; txt[n] && n < (int)sizeof(l) - 1; n++) {
            l[n] = txt[n]; l[n + 1] = '\0';
            w = fb_measure_aa(l, &font_small);
            if (w > UI_CUSTOM_W - 20) break;
            if (txt[n] == ' ') cut = n;
        }
        l[cut] = '\0';
        fb_card_box(fb, r ? 6 : 0, 211, r ? UI_CUSTOM_W - 12 : UI_CUSTOM_W, 29, r, t->surface, t->border, 1);
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(212, 14, &font_small), l, t->muted, &font_small);
        int w2 = fb_measure_aa(txt + cut + 1, &font_small);
        if (w2 > UI_CUSTOM_W - 20) w2 = UI_CUSTOM_W - 20;
        fb_draw_aa_max(fb, (UI_CUSTOM_W - w2) / 2, fb_aa_vcenter_y(225, 14, &font_small), txt + cut + 1, t->muted, &font_small, UI_CUSTOM_W - 20);
        return;
    }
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
    else if (fb_measure_text(txt, 1) <= UI_CUSTOM_W - 12)
        fb_draw_text_centered(fb, UI_CUSTOM_W / 2, by + (bh - 7) / 2, txt, t->muted, 1);
    else {                                                 /* (a long help: two lines) */
        char l[56];
        int n = 0, cut = 0;
        for (; txt[n] && n < 50; n++) { l[n] = txt[n]; if (txt[n] == ' ') cut = n; }
        l[cut] = '\0';
        fb_draw_text_centered(fb, UI_CUSTOM_W / 2, by + bh / 2 - 8, l, t->muted, 1);
        fb_draw_text_max(fb, UI_CUSTOM_W / 2 - fb_measure_text(txt + cut + 1, 1) / 2, by + bh / 2 + 1, txt + cut + 1, t->muted, 1, 304);
    }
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

    /* The action; the mode on the right when both fit */
    int lx = x + 35, lmax = x + w - 6 - lx, mw = fb_measure_text(fs->mode, 1);
    int lw = fb_measure_aa(fs->label, &font_small);
    if (lw + mw + 8 <= lmax) fb_draw_text(fb, x + w - mw - 6, ty_px, fs->mode, fs->led_color, 1);
    if (lw <= lmax) fb_draw_aa(fb, lx, ty_aa, fs->label, t->text, &font_small);
    else fb_draw_text_max(fb, lx, ty_px, fs->label, t->text, 1, lmax);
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

/* the strip's names in one font: the small bitmap one as soon as one of them needs it (BRUTAL, SOFT, GLASS) */
static bool ids_small;
UI_CUSTOM_COLD static void strip_small(const ui_custom_home_state_t *st)
{
    ids_small = st->has_split || st->block_count > 9;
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
    uint16_t lc = act ? t->text : st >= UI_CSTYLE_BRUTAL ? t->muted : t->dim;
    int ty = y, th = h;
    if (st == UI_CSTYLE_BRUTAL) {
        if (act) {
            fb_fill_rect(fb, x, y, w, h, b->color);
            lc = ink_on_acc;
        } else {
            fb_fill_rect(fb, x, y, w, h, t->bg);
            draw_dashed_rect(fb, x, y, w, h, t->dim);
        }
    } else if (st == UI_CSTYLE_SOFT) {
        int r = is_split ? (h >= 18 ? 7 : 5) : 10;
        if (act) fb_rbox_aa(fb, x, y, w, h, r, b->bg);
        else fb_rframe_aa(fb, x, y, w, h, r, 1, t->dim, t->surface);   /* (off: an outline, not nothing) */
        int led_y = is_split ? 2 : 4;
        if (act) {
            fb_rbox_aa(fb, x + w / 2 - 5, y + led_y, 10, 3, 1, b->color);
            ty = y + led_y + 3; th = h - (led_y + 3);
        }
    } else if (st == UI_CSTYLE_GLASS) {
        int r = is_split ? (h >= 18 ? 7 : 5) : 10;
        fb_glass_panel(fb, x, y, w, h, r, act ? b->color : glass_tint, act ? 200 : 60, true, false, t->dim);
        lc = act ? ink_on_acc : t->muted;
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
    if (fb_measure_aa(b->id, &font_small) <= w - 2 && !(st >= UI_CSTYLE_BRUTAL && ids_small))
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
        FB_GATE(y, 1, mix_box(12u, x, y, w, 0, 0));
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
        FB_GATE(y, h, mix_box(13u, x, y, 0, h, 0));
        for (int i = 0; i < h; i++)
            if (y + i >= 0 && y + i < UI_CUSTOM_H && ROW_ON(y + i)) {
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
                                                            const ui_custom_theme_t *t, uint16_t ink_on_acc, int ym)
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
    int max_w = (sty == UI_CSTYLE_STOCK) ? 264 : (sty >= UI_CSTYLE_BRUTAL ? 288 : 296);
    int pw = (sty == UI_CSTYLE_STOCK) ? 14 : (sty == UI_CSTYLE_SOFT ? 34 : (sty == UI_CSTYLE_GLASS ? 34 : 32));
    int ph = (sty == UI_CSTYLE_STOCK) ? 16 : (sty == UI_CSTYLE_SOFT ? 20 : (sty == UI_CSTYLE_GLASS ? 18 : 20));
    int pg = (sty == UI_CSTYLE_STOCK) ? 8 : 5;
    int min_pw = (sty == UI_CSTYLE_STOCK) ? 10 : 18;
    while (units * pw + gaps * pg + fork > max_w && pg > 2) pg--;
    while (units * pw + gaps * pg + fork > max_w && pw > min_pw) pw--;
    if (sty == UI_CSTYLE_STOCK) ph = pw;

    int total = units * pw + gaps * pg + fork;
    int x = ((sty == UI_CSTYLE_STOCK) ? 148 : 160) - total / 2;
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
                                          uint16_t col, int mx)
{
    int w4 = mx >= 4 ? fb_measure_text(ln, 4) : (nw + 1);
    int w3 = mx >= 3 ? fb_measure_text(ln, 3) : (nw + 1);
    int w;
    if (w4 <= nw) {
        fb_draw_text_max(fb, nx, y, ln, col, 4, nw);
        w = w4;
    } else if (w3 <= nw) {
        fb_draw_text_max(fb, nx, y, ln, col, 3, nw);
        w = w3;
    } else if (mx >= 3 && fb_measure_aa(ln, &font_title) <= nw) {
        fb_draw_aa_max(fb, nx, y - 3, ln, col, &font_title, nw);
        w = fb_measure_aa(ln, &font_title);
    } else {
        fb_draw_text_max(fb, nx, y + 3, ln, col, 2, nw);
        w = fb_measure_text(ln, 2);
        if (w > nw) w = nw;
    }
    return nx + w;
}

__attribute__((noinline)) void fb_rbox_aa(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c)
{
    if (w <= 0 || h <= 0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    FB_GATE(y, h, mix(mix_box(14u, x, y, w, h, c), (uint32_t)r));
    int fr = (c >> 11) & 31, fgc = (c >> 5) & 63, fb_c = c & 31;
    int R = 8 * r, R2 = R * R;
    for (int i = 0; i < h; i++) {
        int Y = y + i;
        if (Y < 0 || Y >= UI_CUSTOM_H || !ROW_ON(Y)) continue;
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
    draw_top_status_right(fb, st, t, true);

    if (st->has_menu_icon) {
        int x = 10;
        for (int i = 0; i < 3; i++)
            fb_fill_rect(fb, x, 5 + i * 4, 16, 2, t->text);
        if (st->perf_focus == 5) fb_fill_rect(fb, x, 17, 16, 2, t->accent);
    }
    if (st->edited_word && st->preset_edited)
        fb_draw_aa(fb, st->has_menu_icon ? 34 : 8, 1, "Edited", t->accent, &font_small);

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
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, 34, buf, t->accent, &font_title);
    }

    const char *name = st->name[0] ? st->name : "No preset";
    bool star = st->preset_edited && !st->edited_word;
    int maxw = UI_CUSTOM_W - 24 - (star ? fb_measure_aa("*", &font_huge) + 2 : 0);
    const struct lcd_font *f = st->name_size == 2 ? &font_title
                             : st->name_size == 1 ? &font_big : &font_huge;
    if (f == &font_huge && fb_measure_aa(name, f) > maxw) f = &font_big;
    if (f == &font_big && fb_measure_aa(name, f) > maxw) f = &font_title;
    int tw = fb_measure_aa(name, f);
    if (tw > maxw) tw = maxw;
    int total = tw + (star ? fb_measure_aa("*", f) + 2 : 0);
    int nx = (UI_CUSTOM_W - total) / 2;
    int ny = 64 + (56 - f->height) / 2 + (f == &font_huge ? 0 : 3);
    if (st->perf_focus == 1)
        fb_rframe_aa(fb, nx - 10, 64, total + 20, 56, 10, 2, t->accent, t->bg);
    fb_draw_aa_max(fb, nx, ny, name, st->preset_num ? t->text : t->dim, f, maxw);
    if (star)
        fb_draw_aa_max(fb, nx + tw + 2, ny, "*", t->accent, f, 0);

    if (st->show_scenes && !st->preset_pending) {
        c_put(buf, st->scene_name[st->active_scene & 3u]);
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
        draw_perf_split_strip(fb, st, t, ink_on_acc, 179);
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

    if (st->show_bar) {
        fb_rbox_aa(fb, 6, 210, UI_CUSTOM_W - 12, 26, 8, t->surface);
        const char *tag = st->fs[0].mode;
        int tw = fb_measure_aa(tag, &font_small);
        int x = (UI_CUSTOM_W - tw) / 2;
        if (st->fs_tag_bg)
            fb_rbox_aa(fb, x - 6, 214, tw + 12, 18, 6, st->fs_tag_bg);
        fb_draw_aa(fb, x, 214, tag, st->fs_tag_bg ? UI_RGB565(16, 16, 20) : t->accent, &font_small);
        fb_draw_aa(fb, 14, 214, "<", t->muted, &font_small);
        fb_draw_aa(fb, UI_CUSTOM_W - 20, 214, ">", t->muted, &font_small);
        int w = fb_measure_aa(st->fs[1].label, &font_body);
        int xmax = UI_CUSTOM_W - 22, avail = xmax - x - tw - 8;
        const struct lcd_font *f = &font_body;             /* (small: a long name) */
        if (w > avail || fb_measure_aa(st->fs[0].label, f) > x - 34) { f = &font_small; w = fb_measure_aa(st->fs[1].label, f); }
        int ly = fb_aa_vcenter_y(210, 26, f);
        fb_draw_aa_max(fb, 26, ly, st->fs[0].label, t->text, f, x - 34);
        if (w > avail) w = avail;
        fb_draw_aa_max(fb, xmax - w, ly, st->fs[1].label, t->text, f, w);
    }
    draw_overlays(fb, st, t, 209);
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

/* What sounds without the guitar: the drums, the loop (red: recording, second colour: armed or overdubbing). From x to
 * the right, as far as x1. */
UI_CUSTOM_COLD static void draw_playing(uint16_t *fb, int x, int y, int x1, const ui_custom_home_state_t *st,
                                        const ui_custom_theme_t *t)
{
    uint8_t ls = st->loop_state;
    for (int k = 0; k < 2; k++) {
        if (!(k ? ls != 0u : st->drums_run) || x + 12 > x1) continue;
        uint16_t c = !k ? t->accent : ls == 1u ? t->red : ls == 2u ? t->green : t->amber;
        for (int r = 0; r < 12; r++)
            for (int i = 0; i < 12; i++)
                if (ic12_play[k][r] & (0x800u >> i)) fb_px(fb, x + i, y + r, c);
        x += 16;
    }
}

__attribute__((noinline)) static void draw_top_status_right(uint16_t *fb, const ui_custom_home_state_t *st,
                                                          const ui_custom_theme_t *t, bool aa_bat)
{
    char buf[16], *o;
    bool stock = cur_style == UI_CSTYLE_STOCK;
    int xr = stock ? 312 : cur_style >= UI_CSTYLE_SOFT ? 304 : 314, ty = stock ? 1 : fb_aa_vcenter_y(0, 29, &font_small);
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
        bool in = st->battery_mode == 0 && (stock || pct >= 0);   /* (the % in the icon) */
        int bw = in && !stock ? 27 : 22, bx = xr - bw - 2, by = stock ? 3 : 8, fw = 0;
        if (aa_bat) fb_rframe_aa(fb, bx, by, bw, 13, 2, 1, bc, stock ? t->bg : t->surface);
        else fb_draw_rrect(fb, bx, by, bw, 13, cur_style == UI_CSTYLE_BRUTAL ? 0 : 2, bc, 1);
        fb_fill_rect(fb, bx + bw, by + 4, 2, 5, bc);
        if (pct >= 0) {
            fw = ((bw - 4) * (pct > 100 ? 100 : pct) + 50) / 100;
            if (pct > 0 && fw < 2) fw = 2;
            if (fw > 0) fb_fill_rect(fb, bx + 2, by + 2, fw, 9, bc);
        }
        if (in) {
            if (pct >= 0) c_put_u(buf, (uint32_t)pct);
            else c_put(buf, "--");
            int x = bx + bw / 2 - fb_measure_text(buf, 1) / 2;
            for (const char *p = buf; *p; p++, x += 6) {
                const uint8_t *g = glyph5x7(*p);
                for (int col = 0; col < 5; col++)
                    for (int row = 0; row < 7; row++)
                        if (g[col] & (1u << row))
                            fb_px(fb, x + col, by + 3 + row, x + col < bx + 2 + fw ? t->bg : t->text);
            }
            if (st->battery_charging && !stock) { draw_bat_bolt(fb, bx - 5, by + 6, false, t); bx -= 5; }
        } else if (st->battery_charging) draw_bat_bolt(fb, bx + 11, by + 6, fw >= 9, t);
        xr = bx - 8;
    }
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
    if (stock && st->show_dsp) {
        c_put(c_put_u(buf, st->dsp_load), "%");
        xr -= fb_measure_aa(buf, &font_small) + 7;
        fb_draw_aa(fb, xr, ty, buf, st->dsp_load >= 90 ? t->red : t->text, &font_small);
        xr -= fb_measure_aa("DSP", &font_small) + 4;
        fb_draw_aa(fb, xr, ty, "DSP", t->muted, &font_small);
    }
    if (stock) {
        int n = st->drums_run + (st->loop_state != 0u);
        draw_playing(fb, xr - 16 * n - 4, 3, xr, st, t);
    }
}

uint16_t blend565(uint16_t dst, uint16_t src, int alpha256) { return mix565(dst, src, alpha256); }

/* Smooth dithered ambient luminous backdrop so frosted glass has depth with zero RGB565 banding */
UI_CUSTOM_COLD static void glass_backdrop_make(uint16_t *fb, const ui_custom_theme_t *t)
{
    uint16_t orb1 = t->accent;
    uint16_t orb2 = t->is_mono ? t->surface2
                  : mix565(t->accent, UI_RGB565(0x5E, 0x5C, 0xE6), 176); /* Apple indigo */
    uint16_t orb3 = t->is_mono ? t->muted
                  : mix565(t->accent, t->is_light ? UI_RGB565(0xE0, 0xE7, 0xFF) : UI_RGB565(0x9E, 0x7A, 0xFF), 130);
    static const int8_t bayer[4] = {-3, 3, 1, -1};
    int k1 = t->is_light ? 44 : 46;
    int k2 = t->is_light ? 40 : 44;
    int k3 = t->is_light ? 18 : 16;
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
                if (a > 0) c = mix565(c, orb1, a > 255 ? 255 : a);
            }
            int dx2 = x - 266, d2 = dx2 * dx2 + y2;
            if (d2 < 30000) {
                int a = ((30000 - d2) * k2) / 30000 + dth;
                if (a > 0) c = mix565(c, orb2, a > 255 ? 255 : a);
            }
            int dx3 = x - 168, d3 = dx3 * dx3 + y3;
            if (d3 < 18000) {
                int a = ((18000 - d3) * k3) / 18000 + dth;
                if (a > 0) c = mix565(c, orb3, a > 255 ? 255 : a);
            }
            row[x] = c;
        }
    }
}

/* It depends on the colours only and takes long to compute: kept, and copied from then on */
static uint16_t glass_bg[UI_CUSTOM_W * UI_CUSTOM_H] UI_CUSTOM_SDRAM;
UI_CUSTOM_FAST static void fb_glass_backdrop(uint16_t *fb, const ui_custom_theme_t *t)
{
    static uint32_t made;
    uint32_t key = mix_xy(mix_box(15u, t->bg, t->accent, t->surface2, t->muted, t->is_mono), t->is_light, 0) | 1u;
    FB_GATE(0, UI_CUSTOM_H, key);
    if (made != key) { made = key; glass_backdrop_make(glass_bg, t); }
    for (int y = 0; y < UI_CUSTOM_H; y++) {
        if (!ROW_ON(y)) continue;
        px2_t *d = (px2_t *)(void *)(fb + y * UI_CUSTOM_W);
        const px2_t *q = (const px2_t *)(const void *)(glass_bg + y * UI_CUSTOM_W);
        for (int n = UI_CUSTOM_W / 8; n; n--, d += 4, q += 4) { d[0] = q[0]; d[1] = q[1]; d[2] = q[2]; d[3] = q[3]; }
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
    FB_GATE(y, h + 1, mix(mix_xy(mix(mix_box(16u, x, y, w, h, tint), (uint32_t)r), alpha, bright_rim | focus_ring << 1), acc));
    int R = 8 * r, R2 = R * R;
    bool lens = focus_ring || alpha >= 190;                /* reflections only on what is selected or active */

    /* Subtle floating contact shadow below capsule */
    if (h >= 20 && y + h < UI_CUSTOM_H && ROW_ON(y + h)) {
        int sy = y + h;
        int sx0 = x + r, sx1 = x + w - r;
        if (sx0 < 0) sx0 = 0;
        if (sx1 > UI_CUSTOM_W) sx1 = UI_CUSTOM_W;
        for (int px = sx0; px < sx1; px++)
            fb[sy * UI_CUSTOM_W + px] = mix565(fb[sy * UI_CUSTOM_W + px], black, 64);
    }

    for (int i = 0; i < h; i++) {
        int Y = y + i;
        if (Y < 0 || Y >= UI_CUSTOM_H || !ROW_ON(Y)) continue;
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
                        uint16_t p = mix565(fb[Y * UI_CUSTOM_W + lx], tint, la);
                        if (focus_ring) p = mix565(fb[Y * UI_CUSTOM_W + lx], acc, 255 * cv / 16);
                        else if (bright_rim) p = mix565(p, white, (i < h / 2 ? 72 : 26) * cv / 16);
                        fb[Y * UI_CUSTOM_W + lx] = p;
                    }
                    if (rx != lx && rx >= 0 && rx < UI_CUSTOM_W) {
                        uint16_t p = mix565(fb[Y * UI_CUSTOM_W + rx], tint, la);
                        if (focus_ring) p = mix565(fb[Y * UI_CUSTOM_W + rx], acc, 255 * cv / 16);
                        else if (bright_rim) p = mix565(p, white, (i < h / 2 ? 72 : 26) * cv / 16);
                        fb[Y * UI_CUSTOM_W + rx] = p;
                    }
                }
            }
        }
        /* Layered vertical optical sheen (crisp specular band near top, subtle bounce near bottom) */
        int sheen = !lens ? 0 : (i == 1) ? 58 : (i == 2 ? 34 : (i < h / 3 ? 18 : 0));
        int bot_bounce = lens && (i == h - 2) ? 26 : 0;
        int x0 = x + edge_k, x1 = x + w - edge_k;
        if (x0 < 0) x0 = 0;
        if (x1 > UI_CUSTOM_W) x1 = UI_CUSTOM_W;
        uint16_t *row = fb + Y * UI_CUSTOM_W;
        bool plain = cy < 0 && i > 0 && i < h - 1 && !sheen && !bot_bounce && !(focus_ring && (i == 1 || i == h - 2));
        for (int px = x0; px < x1; px++) {
            if (plain && px > x0)                          /* (most of it: the tint only, between the two rims) */
                for (; px < x1 - 1; px++) row[px] = mix565(row[px], tint, alpha);
            uint16_t p = mix565(row[px], tint, alpha);
            if (sheen > 0) p = mix565(p, white, sheen);
            if (bot_bounce > 0) p = mix565(p, white, bot_bounce);
            bool on_top = (i == 0);
            bool on_bot = (i == h - 1);
            bool on_side = (px == x0 || px == x1 - 1) && (cy < 0);
            if (cy >= 0 && !on_top && !on_bot) {           /* (the rim goes round the corner) */
                int k = px - x < x + w - 1 - px ? px - x : x + w - 1 - px;
                int dx = R - 8 * k - 4, dy = R - 8 * cy - 4, in = R - (focus_ring ? 14 : 8);
                on_side = k < r && in > 0 && dx * dx + dy * dy >= in * in;
            }
            if (focus_ring && (on_top || on_bot || on_side || i == 1 || i == h - 2))
                p = acc;
            else if (bright_rim && on_top)
                p = mix565(p, white, lens ? 140 : 72);
            else if (bright_rim && on_bot)
                p = mix565(p, white, 26);
            else if (bright_rim && on_side)
                p = mix565(p, white, 40);
            row[px] = p;
        }
    }
}

/* ---- BRUTAL, SOFT and GLASS: one Performance Home, three skins (fb_card_box, draw_perf_chain_block) ---- */
uint16_t ink_on(const ui_custom_theme_t *t)         /* text on the accent */
{
    return (t->is_light && t->is_mono) ? t->surface : t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
}

/* The largest font name s fits in (from size: 0 huge, 1 big, 2 title), on one line or, with room, on two: *cut is then
 * the space between them. Body, cut short, when nothing fits. */
UI_CUSTOM_COLD static const struct lcd_font *name_fit(const char *s, int size, int w, int h, int *cut)
{
    static const struct lcd_font *const UI_CUSTOM_RO fonts[4] = {&font_huge, &font_big, &font_title, &font_body};
    char head[32];
    for (int i = size; i < 4; i++) {
        const struct lcd_font *f = fonts[i];
        *cut = 0;
        if (fb_measure_aa(s, f) <= w) return f;
        if (f->height * 8 / 5 > h) continue;
        int best = w + 1;
        for (int k = 0; s[k] && k < (int)sizeof(head) - 1; k++) {
            if (s[k] == ' ' && k) {
                head[k] = '\0';
                int a = fb_measure_aa(head, f), b = fb_measure_aa(s + k + 1, f);
                if (b > a) a = b;
                if (a < best) { best = a; *cut = k; }
            }
            head[k] = s[k];
        }
        if (*cut) return f;
    }
    return &font_body;
}

UI_CUSTOM_COLD static void draw_name_fit(uint16_t *fb, int x, int y, int w, int h, const char *name, bool star,
                                         int size, const ui_custom_theme_t *t)
{
    char s[32];
    int cut = 0;
    char *e = c_put(s, name);
    if (star) c_put(e, "*");
    const struct lcd_font *f = name_fit(s, size, w, h, &cut);
    int pitch = f->height * 27 / 32, ty = fb_aa_vcenter_y(y, cut ? h - pitch : h, f);
    *e = '\0';
    if (cut) {
        s[cut] = '\0';
        fb_draw_aa_max(fb, x, ty, s, t->text, f, w);
        ty += pitch;
    }
    const char *l = cut ? s + cut + 1 : s;
    int lw = fb_measure_aa(l, f), sw = star ? fb_measure_aa("*", f) : 0;
    if (lw > w - sw) lw = w - sw;
    fb_draw_aa_max(fb, x, ty, l, t->text, f, w - sw);
    if (star) fb_draw_aa_max(fb, x + lw, ty, "*", t->accent, f, 0);
}

UI_CUSTOM_COLD static void draw_menu_icon(uint16_t *fb, int x, bool foc, const ui_custom_theme_t *t)
{
    fb_card_box(fb, x, 6, 24, 19, 6, foc ? t->accent : t->surface2, foc ? t->accent : t->border, foc ? 2 : 1);
    for (int i = 0; i < 3; i++) fb_fill_rect(fb, x + 6, 10 + i * 4, 12, 2, foc ? ink_on(t) : t->text);
}

UI_CUSTOM_FAST static void render_polished_perf_home(uint16_t *fb, const ui_custom_home_state_t *st,
                                                     const ui_custom_theme_t *t)
{
    char buf[24];
    const bool brutal = cur_style == UI_CSTYLE_BRUTAL;
    const uint16_t ink = ink_on(t);
    /* the bands, from the bottom up: footswitches (unless off), chain, scenes; the preset takes the rest */
    const int m = brutal ? 0 : 8, W = UI_CUSTOM_W - 2 * m, R = brutal ? 0 : 12, g = brutal ? -1 : 6;
    const int fh = brutal ? 44 : 40, end = brutal ? UI_CUSTOM_H : 234, fy = end - fh;
    const int ch = st->has_split ? 50 : 42, cy = (st->show_bar ? fy - g : end) - ch;
    const int sh = 28, sy = cy - g - sh;
    const int hy = brutal ? 29 : 33, hh = (st->show_scenes ? sy : cy) - g - hy;
    const uint8_t foc = st->perf_focus;

    ui_style_backdrop(fb, t);
    draw_top_bar_frame(fb, t);
    int lx = m + 6;
    if (st->has_menu_icon) { draw_menu_icon(fb, lx - 2, foc == 5u, t); lx += 28; }
    c_put(c_put_u(buf, st->bpm), " BPM");
    fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 30, &font_small), buf, t->muted, &font_small);
    draw_playing(fb, lx + fb_measure_aa(buf, &font_small) + 7, 9, st->show_dsp ? 132 : 200, st, t);
    if (st->show_dsp) draw_dsp_text(fb, 0, st->dsp_load, t, true);
    draw_top_status_right(fb, st, t, !brutal);

    /* the preset: its number, its name as large as it fits, the edited mark */
    fb_card_box(fb, m, hy, W, hh, R, t->surface, foc == 1u ? t->accent : t->border, foc == 1u ? 2 : 1);
    {
        const bool word = st->edited_word && st->preset_edited, wait = st->preset_pending;
        const int bw = 58, bx = m + 9, bh = hh - 18 > 56 ? 56 : hh - 18, wh = word ? 16 : 0;
        const int nh = bh - wh, by = hy + (hh - bh) / 2;
        if (st->preset_num) c_put_pad2(buf, st->preset_num);
        else c_put(buf, "--");
        bool solid = wait || brutal;
        fb_card_box(fb, bx, by, bw, nh, brutal ? 0 : 10, wait ? t->amber : brutal ? t->accent : t->surface2,
                    solid ? t->accent : t->border, 1);
        const struct lcd_font *nf = nh >= 38 && fb_measure_aa(buf, &font_big) <= bw - 6 ? &font_big : &font_title;
        fb_draw_aa_max(fb, bx + (bw - fb_measure_aa(buf, nf)) / 2, fb_aa_vcenter_y(by, nh, nf), buf,
                       solid ? ink : t->accent, nf, 0);
        if (word)
            fb_draw_aa_centered(fb, bx + bw / 2, fb_aa_vcenter_y(by + nh + 2, 14, &font_small), ui_case(st->edited_txt), t->accent, &font_small);
        int nx = bx + bw + 11;
        draw_name_fit(fb, nx, hy + 3, m + W - 8 - nx, hh - 6, st->name[0] ? st->name : "No preset",
                      st->preset_edited && !word, st->name_size, t);
    }

    if (st->show_scenes) {
        const bool sfoc = foc == 2u || foc == 3u;
        const int cw = (W - (brutal ? 0 : 6)) / 4, in = brutal ? 0 : 3;
        fb_card_box(fb, m, sy, W, sh, R, t->surface, sfoc ? t->accent : t->border, sfoc ? 2 : 1);
        for (int i = 0; i < 4; i++) {
            int x = m + in + i * cw;
            bool act = st->active_scene == i;
            if (act)
                fb_card_box(fb, x + 1, sy + 3, cw - 2, sh - 6, brutal ? 0 : 9, t->accent, foc == 3u ? t->text : t->accent, foc == 3u ? 2 : 1);
            fb_draw_aa_centered(fb, x + cw / 2, fb_aa_vcenter_y(sy, sh, &font_small), st->scene_name[i], act ? ink : t->muted, &font_small);
        }
    }

    fb_card_box(fb, m, cy, W, ch, R, t->surface, foc == 6u ? t->accent : t->border, foc == 6u ? 2 : 1);
    strip_small(st);
    if (!st->block_count && !st->has_split)
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(cy, ch, &font_small), ui_case("EMPTY CHAIN"), t->muted, &font_small);
    else if (st->has_split)
        draw_perf_split_strip(fb, st, t, ink, cy + ch / 2);
    else {
        int n = st->block_count, pw = 42, pg = 6, ph = 28;
        while (n * pw + (n - 1) * pg > W - 14 && pg > 3) pg--;
        while (n * pw + (n - 1) * pg > W - 14 && pw > 20) pw--;
        int x = (UI_CUSTOM_W - (n * pw + (n - 1) * pg)) / 2, py = cy + (ch - ph) / 2;
        for (int i = 0; i < n; i++, x += pw + pg) {
            draw_perf_chain_block(fb, x, py, pw, ph, &st->blocks[i], st->blocks[i].active, t, ink, t->surface2, false);
            if (i + 1 < n) draw_chain_wire_h(fb, x + pw, cy + ch / 2, pg, t->muted);
        }
    }

    if (st->show_bar)
        for (int i = 0; i < 2; i++) {
            const ui_custom_fs_card_t *fs = &st->fs[i];
            int w = (W - g) / 2, x = m + i * (w + g);
            uint16_t lc = fs->led_color ? fs->led_color : t->dim;
            fb_card_box(fb, x, fy, w, fh, R, t->surface, t->border, 1);
            fb_rbox_aa(fb, x + 10, fy + 7, 9, 9, brutal ? 0 : 4, lc);
            c_put(c_put(buf, i ? "FS2  " : "FS1  "), fs->mode);
            fb_draw_aa(fb, x + 25, fb_aa_vcenter_y(fy + 3, 17, &font_small), buf, t->muted, &font_small);
            const struct lcd_font *f = fb_measure_aa(fs->label, &font_body) <= w - 18 ? &font_body : &font_small;
            fb_draw_aa_max(fb, x + 10, fb_aa_vcenter_y(fy + 20, fh - 24, f), fs->label, t->text, f, w - 18);
        }
    draw_overlays(fb, st, t, 199);
}

/* The Live view: what a stage needs, read from standing up: the preset's name, the scene, the footswitches' jobs */
static void render_live_view(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    char buf[24];
    const bool brutal = cur_style == UI_CSTYLE_BRUTAL;
    const int R = brutal ? 0 : 12, fy = 184, fh = 50, sy = 128, sh = 50;
    const uint8_t foc = st->perf_focus;
    ui_style_backdrop(fb, t);
    draw_top_bar_frame(fb, t);
    if (st->preset_num) c_put_pad2(buf, st->preset_num);
    else c_put(buf, "--");
    int lx = 14, ty = fb_aa_vcenter_y(0, 30, &font_body);
    fb_draw_aa(fb, lx, ty, buf, st->preset_pending ? t->amber : t->accent, &font_body);
    lx += fb_measure_aa(buf, &font_body) + 10;
    if (st->edited_word && st->preset_edited) c_put(buf, ui_case(st->edited_txt));
    else c_put(c_put_u(buf, st->bpm), " BPM");
    fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 30, &font_small), buf, t->muted, &font_small);
    draw_playing(fb, lx + fb_measure_aa(buf, &font_small) + 8, 9, 200, st, t);
    draw_top_status_right(fb, st, t, !brutal);

    const int nh = (st->show_scenes ? sy : st->show_bar ? fy : 234) - 6 - 32;
    if (foc == 1u) fb_card_box(fb, 6, 32, UI_CUSTOM_W - 12, nh, R, t->surface, t->accent, 2);
    draw_name_fit(fb, 14, 34, UI_CUSTOM_W - 28, nh - 4, st->name[0] ? st->name : "No preset",
                  st->preset_edited && !st->edited_word, 0, t);
    if (st->show_scenes) {
        const char *s = st->scene_name[st->active_scene & 3u];
        fb_card_box(fb, 6, sy, UI_CUSTOM_W - 12, sh, R, t->accent, foc >= 2u ? t->text : t->accent, foc >= 2u ? 3 : 1);
        const struct lcd_font *f = &font_big;
        int nw = 0;
        if (s[0] != 'S' || s[5] != ' ') {                  /* (a name: its number before it) */
            c_put_u(buf, st->active_scene + 1u);
            nw = fb_measure_aa(buf, &font_title) + 12;
        }
        int x = (UI_CUSTOM_W - nw - fb_measure_aa(s, f)) / 2;
        if (nw) fb_draw_aa(fb, x, fb_aa_vcenter_y(sy, sh, &font_title), buf, ink_on(t), &font_title);
        fb_draw_aa_max(fb, x + nw, fb_aa_vcenter_y(sy, sh, f), s, ink_on(t), f, 0);
    }
    if (st->show_bar)
        for (int i = 0; i < 2; i++) {
            const ui_custom_fs_card_t *fs = &st->fs[i];
            int w = 151, x = 6 + i * (w + 6);
            fb_card_box(fb, x, fy, w, fh, R, t->surface, t->border, 1);
            fb_rbox_aa(fb, x + 10, fy + 7, 9, 9, brutal ? 0 : 4, fs->led_color ? fs->led_color : t->dim);
            c_put(c_put(buf, i ? "FS2  " : "FS1  "), fs->mode);
            fb_draw_aa(fb, x + 25, fb_aa_vcenter_y(fy + 3, 17, &font_small), buf, t->muted, &font_small);
            const struct lcd_font *f = fb_measure_aa(fs->label, &font_title) <= w - 16 ? &font_title
                                     : fb_measure_aa(fs->label, &font_body) <= w - 16 ? &font_body : &font_small;
            fb_draw_aa_max(fb, x + 10, fb_aa_vcenter_y(fy + 20, fh - 23, f), fs->label, t->text, f, w - 16);
        }
    draw_overlays(fb, st, t, 199);
}

UI_CUSTOM_FAST void ui_render_performance_home(uint16_t *fb, const ui_custom_home_state_t *st,
                                               const ui_custom_theme_t *t)
{
    if (st->live) {
        render_live_view(fb, st, t);
        return;
    }
    if (cur_style == UI_CSTYLE_STOCK) {
        render_stock_perf_home(fb, st, t);
        return;
    }
    if (cur_style >= UI_CSTYLE_BRUTAL) {
        render_polished_perf_home(fb, st, t);
        return;
    }
    char buf[24];
    /* no footswitch bar: the rest moves down into its place */
    const int d1 = st->show_bar ? 0 : 8, d2 = st->show_bar ? 0 : 18, d3 = st->show_bar ? 0 : 28;
    uint16_t ink_on_acc = (t->is_light && t->is_mono) ? t->surface
                        : (t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg);
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    /* 1. Top Bar (y = 0..29, h = 30, visual center = 14.5): [<<] [≡] BPM   DSP XX%   BT USB BAT% */
    draw_top_bar_frame(fb, t);

    {
        int lx = 6;
        int ty = fb_aa_vcenter_y(0, 29, &font_small);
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
        draw_playing(fb, lx + fb_measure_aa(buf, &font_small) + 7, 9, st->show_dsp ? 132 : 200, st, t);
    }

    if (st->show_dsp) draw_dsp_text(fb, 0, st->dsp_load, t, true);
    draw_top_status_right(fb, st, t, false);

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
            int ny = d1 + (st->preset_pending ? 38 : 44);
            if (cur_style == UI_CSTYLE_GHIBLI && !t->is_light) fb_draw_text(fb, 8, ny + 2, buf, sh_c, 5);
            fb_draw_text(fb, 6, ny, buf, num_c, 5);
        } else {
            if (st->preset_num > 0) c_put_pad2(buf, st->preset_num);
            else c_put(buf, "--");
            int ny = d1 + (st->preset_pending ? 32 : 39);
            if (cur_style == UI_CSTYLE_GHIBLI && !t->is_light) fb_draw_text(fb, 11, ny + 2, buf, sh_c, 7);
            fb_draw_text(fb, 9, ny, buf, num_c, 7);
        }
        if (st->preset_pending) {
            fb_card_box(fb, 8, 84 + d1, 74, 16, 3, t->amber_dark, t->amber, 1);
            fb_draw_aa_centered(fb, 45, fb_aa_vcenter_y(84 + d1, 16, &font_small), "WAIT...", t->amber, &font_small);
        }
    }

    {
        int box_x = (st->preset_num >= 100u) ? 98 : 94;
        int box_w = 314 - box_x;
        bool hfoc = (st->perf_focus == 1u);
        if (cur_style == UI_CSTYLE_GHIBLI) {
            if (hfoc) {
                /* Crisp 8-bit L-bracket focus frame without heavy nested box */
                int by = 30 + d1, bh = 68;
                fb_hline(fb, box_x, by, 10, t->accent); fb_vline(fb, box_x, by, 10, t->accent);
                fb_hline(fb, box_x + box_w - 10, by, 10, t->accent); fb_vline(fb, box_x + box_w - 1, by, 10, t->accent);
                fb_hline(fb, box_x, by + bh - 1, 10, t->accent); fb_vline(fb, box_x, by + bh - 10, 10, t->accent);
                fb_hline(fb, box_x + box_w - 10, by + bh - 1, 10, t->accent); fb_vline(fb, box_x + box_w - 1, by + bh - 10, 10, t->accent);
            }
        } else if (hfoc) {
            fb_card_box(fb, box_x, 31 + d1, box_w, 69, 4, t->surface, t->accent, 2);
        }

        int nx = box_x + 10, nw = box_w - 20;
        const char *l1 = st->name_line1, *l2 = st->name_line2;
        const bool gho = cur_style == UI_CSTYLE_GHIBLI;
        const int mx = st->name_size == 2 ? 2 : gho ? (st->name_size == 1 ? 4 : 3) : (st->name_size == 1 ? 3 : 4);
        int l1_end = nx, star_y = 39 + d1;

        if (!l2[0]) {
            const char *ln = l1[0] ? l1 : "NO PRESET";
            bool s4 = mx >= 4 && fb_measure_text(ln, 4) <= nw;
            star_y = d1 + (s4 ? 51 : (fb_measure_text(ln, 3) <= nw ? 54 : 53));
            l1_end = draw_hero_line(fb, nx, star_y, nw, ln, t->text, mx);
        } else {
            int l2_lim = hfoc && gho ? (nw - 42) : nw;
            bool both4 = mx >= 4 && fb_measure_text(l1, 4) <= nw && fb_measure_text(l2, 4) <= l2_lim;
            int m2 = both4 ? 4 : mx > 3 ? 3 : mx;
            l1_end = draw_hero_line(fb, nx, d1 + (both4 ? 34 : 38), nw, l1, t->text, m2);
            int l2_end = draw_hero_line(fb, nx, d1 + (both4 ? 66 : 65), both4 ? l2_lim : nw, l2, gho ? t->accent : t->text, m2);
            if (gho) { l1_end = l2_end; star_y = d1 + 66; }
        }

        if (st->preset_edited && st->edited_word)
            fb_draw_aa(fb, 8, fb_aa_vcenter_y(104 + d2, 26, &font_small), st->edited_txt, gho ? t->amber : t->accent, &font_small);
        else if (st->preset_edited) {
            int sx = (l1_end < 292) ? (l1_end + 6) : 292;
            fb_draw_char(fb, sx, star_y, '*', (cur_style == UI_CSTYLE_GHIBLI) ? t->amber : t->accent, 2);
        }
        if (hfoc && cur_style == UI_CSTYLE_GHIBLI) {
            fb_draw_char(fb, box_x + box_w - 18, 40 + d1, '>', t->amber, 2);
        }
    }

    /* 3. Centered Scenes Strip (S1..S4) + Preset Settings Gear (visible only when selecting) */
    {
        const int sc_w = 36, sc_gap = 5, sc_y = 104 + d2, sc_h = 26;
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
        draw_perf_gear_btn(fb, 288, 107 + d2, st->perf_focus == 4u, t);
    }

    /* 4. Compact Chain Strip (y = 138..190, h = 52; outline only when focused) */
    if (st->perf_focus == 6u) {
        fb_card_box(fb, 6, 138 + d3, UI_CUSTOM_W - 12, 52, cur_style == UI_CSTYLE_GHIBLI ? 2 : 6,
                    t->surface, t->accent, 2);
    }

    if (st->block_count == 0) {
        fb_card_box(fb, 102, 153 + d3, 116, 22, 4, t->surface, st->perf_focus == 6u ? t->accent : t->dim, 1);
        fb_draw_aa_centered(fb, 160, fb_aa_vcenter_y(153 + d3, 22, &font_small), "EMPTY CHAIN",
                            st->perf_focus == 6u ? t->accent : t->dim, &font_small);
    } else if (st->has_split) {
        draw_perf_split_strip(fb, st, t, ink_on_acc, 164 + d3);
    } else {
        int n = st->block_count > UI_CUSTOM_MAX_BLOCKS ? UI_CUSTOM_MAX_BLOCKS : st->block_count;
        int pill_w = 34, pill_gap = 4, pill_h = 22;
        if (n > 8) {
            pill_gap = 2;
            pill_w = (296 - (n - 1) * pill_gap) / n;
        }
        int total_w = n * pill_w + (n - 1) * pill_gap;
        int start_x = (UI_CUSTOM_W - total_w) / 2;
        int py = 153 + d3;
        if (n > 1) {
            if (cur_style == UI_CSTYLE_GHIBLI) {
                for (int wx = start_x + pill_w / 2; wx < start_x + total_w - pill_w / 2; wx += 4)
                    fb_fill_rect(fb, wx, 163 + d3, 2, 2, t->dim);
            } else {
                fb_hline(fb, start_x + pill_w / 2, 164 + d3, total_w - pill_w, t->border);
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
    if (st->show_bar) {
        draw_fs_card(fb, 8, 198, 148, 28, "FS1", &st->fs[0], t);
        draw_fs_card(fb, 164, 198, 148, 28, "FS2", &st->fs[1], t);
    }

    /* Modal & transient overlays */
    draw_overlays(fb, st, t, 199);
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

UI_CUSTOM_FN static void draw_tile(uint16_t *fb, int x, int y, int w, int h, const ui_custom_block_t *b, bool is_sel,
                                   bool dim_row, const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    uint8_t sty = cur_style;
    bool gh = (sty == UI_CSTYLE_GHIBLI);
    bool act = b->active && !dim_row;
    bool solid = (gh || sty == UI_CSTYLE_BRUTAL || sty == UI_CSTYLE_GLASS) && act;
    int ring_r = 6;

    if (sty == UI_CSTYLE_GLASS) {
        uint16_t glass_tint = blend565(t->surface, t->text, 18);
        fb_glass_panel(fb, x, y, w, h, 10, act ? b->color : glass_tint,
                       act ? 200 : 70, true, false, t->accent);
        ring_r = 10;
    } else if (sty == UI_CSTYLE_BRUTAL) {
        if (act) {
            fb_fill_rect(fb, x, y, w, h, b->color);
        } else {
            fb_fill_rect(fb, x, y, w, h, t->bg);
            draw_dashed_rect(fb, x, y, w, h, t->dim);
        }
        ring_r = 0;
    } else if (sty == UI_CSTYLE_SOFT) {
        if (act) fb_rbox_aa(fb, x, y, w, h, 10, b->bg);
        else fb_rframe_aa(fb, x, y, w, h, 10, 1, t->dim, t->surface);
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

    uint16_t off_c = sty >= UI_CSTYLE_BRUTAL ? t->muted : t->dim;
    uint16_t ink2 = (t->is_light && t->is_mono) ? t->surface
                  : (t->is_light ? 0xFFFF : t->bg);
    uint16_t ic_col  = !b->active ? off_c : (dim_row ? t->muted : (solid ? ink2 : b->color));
    uint16_t lbl_col = !b->active ? off_c : (dim_row ? t->muted : (solid ? ink2 : t->text));
    int icon_y = y + (h >= 42 ? 6 : 4);
    int lbl_y  = y + h - (h >= 42 ? 18 : 16);
    fb_draw_icon14(fb, x + (w - 14) / 2, icon_y, b->icon, ic_col);
    if (fb_measure_aa(b->id, &font_small) <= w - 4)
        fb_draw_aa_centered(fb, x + w / 2, lbl_y, b->id, lbl_col, &font_small);
    else
        fb_draw_text_centered(fb, x + w / 2, y + h - (h >= 42 ? 13 : 12), b->id, lbl_col, 1);

    if (is_sel) {
        uint16_t ring = st->moving_block || sty >= UI_CSTYLE_BRUTAL ? t->accent : t->text;
        if (sty >= UI_CSTYLE_BRUTAL) {                     /* (a gap: it shows on a block of its own colour too) */
            fb_draw_rrect(fb, x - 1, y - 1, w + 2, h + 2, ring_r, t->bg, 1);
            fb_draw_rrect(fb, x - 3, y - 3, w + 6, h + 6, ring_r ? ring_r + 2 : 0, ring, 2);
        } else
            fb_draw_rrect(fb, x - 2, y - 2, w + 4, h + 4, ring_r, ring, 2);
        if (st->moving_block) {
            fb_draw_text(fb, x + 2, y - 10, "<", t->accent, 1);
            fb_draw_text(fb, x + w - 7, y - 10, ">", t->accent, 1);
        }
    }
}

static void draw_block_tile(uint16_t *fb, int x, int y, int w, int h, int idx, bool dim_row,
                            const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    draw_tile(fb, x, y, w, h, &st->blocks[idx], st->chain_focus == UI_CF_BLOCK && (int)st->selected_block == idx,
              dim_row, st, t);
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
        fb_draw_aa_centered(fb, 160, fb_aa_vcenter_y(114, 34, &font_small), ui_case("EMPTY CHAIN (+ TO ADD)"),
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

/* the Split in the chain view: its tile, then its rows A (above) and B (below) from the fork to the merge, each with
 * its own "+", all on the way of the knob. Laid out from x = 0 first; a chain wider than the canvas scrolls to the
 * knob's tile, and a tile that would be cut by the edge is left out (the arrows say there is more) */
enum { SPLIT_ITEMS = UI_CUSTOM_MAX_BLOCKS + 5, SI_SPLIT = -1, SI_ADD = -2 };
typedef struct { int16_t x, w; int8_t idx, lane; uint8_t focus; bool sel; } split_item_t;

UI_CUSTOM_FN static int split_item(split_item_t *it, int n, int x, int w, int idx, int lane, uint8_t focus,
                                   const ui_custom_home_state_t *st)
{
    if (n >= SPLIT_ITEMS) return n;
    it[n] = (split_item_t){(int16_t)x, (int16_t)w, (int8_t)idx, (int8_t)lane, focus,
                           st->chain_focus == focus && (focus != UI_CF_BLOCK || (int)st->selected_block == idx)};
    return n + 1;
}

__attribute__((noinline)) static void render_free_split_routing(uint16_t *fb, const ui_custom_home_state_t *st,
                                                     const ui_custom_theme_t *t)
{
    static const int16_t UI_CUSTOM_RO ly[3] = {128, 96, 160};   /* the wire's y: main, A, B */
    split_item_t it[SPLIT_ITEMS];
    int n = 0, cnt[3] = {0, 0, 0}, end[3] = {0, 0, 0};
    for (int i = 0; i < st->block_count; i++) cnt[st->blocks[i].lane <= 2u ? st->blocks[i].lane : 0]++;
    int widest = cnt[1] > cnt[2] ? cnt[1] : cnt[2];
    int cols = cnt[0] + 1 + (widest ? widest : 1);
    const int tw = cols > 5 ? 36 : 40, th = 42, gap = 6, add_w = 20, fork = 7;

    int x = 0;
    if (st->has_add0) { n = split_item(it, n, x, add_w, SI_ADD, 0, UI_CF_ADD0, st); x += add_w + gap; }
    for (int i = 0; i < st->block_count; i++)
        if (st->blocks[i].lane == 0u && !st->blocks[i].is_post) {
            n = split_item(it, n, x, tw, i, 0, UI_CF_BLOCK, st);
            x += tw + gap;
        }
    n = split_item(it, n, x, tw, SI_SPLIT, 0, UI_CF_SPLIT, st);
    int split_x = x + tw + fork, rows_x = split_x + fork, rows_w = tw;
    for (int l = 1; l <= 2; l++) {
        bool add = l == 1 ? st->split_add_a : st->split_add_b;
        x = rows_x;
        for (int i = 0; i < st->block_count; i++)
            if (st->blocks[i].lane == l) { n = split_item(it, n, x, tw, i, l, UI_CF_BLOCK, st); x += tw + gap; }
        if (add) {                                         /* (an empty row's "+" is as wide as a block) */
            int w = cnt[l] ? add_w : tw;
            n = split_item(it, n, x, w, SI_ADD, l, l == 1 ? UI_CF_ADDA : UI_CF_ADDB, st);
            x += w + gap;
        }
        end[l] = x > rows_x ? x - gap : rows_x;
        if (end[l] - rows_x > rows_w) rows_w = end[l] - rows_x;
    }
    int mix_x = rows_x + rows_w + fork;
    x = mix_x + fork;
    for (int i = 0; i < st->block_count; i++)
        if (st->blocks[i].lane == 0u && st->blocks[i].is_post) {
            n = split_item(it, n, x, tw, i, 0, UI_CF_BLOCK, st);
            x += tw + gap;
        }
    if (st->has_add) { n = split_item(it, n, x, add_w, SI_ADD, 0, UI_CF_ADD, st); x += add_w + gap; }
    int span = x - gap;

    const int vx0 = 20, vw = UI_CUSTOM_W - 44;
    int fl = -1, fr = -1;
    for (int i = 0; i < n; i++) if (it[i].sel) { fl = it[i].x; fr = fl + it[i].w; }
    int scroll = chain_scroll_calc(fl, fr, span, vw);
    bool wide = span > vw;
    int off = wide ? vx0 - scroll : (UI_CUSTOM_W - span) / 2;
    int lo = wide ? 14 : 0, hi = wide ? UI_CUSTOM_W - 14 : UI_CUSTOM_W;

    /* the wires, then the tiles over them */
    uint16_t wire = t->muted, wr = st->split_active ? t->muted : t->border;
#define WIRE(xa, xb, y, c) do { int a_ = (xa), b_ = (xb); if (a_ < lo) a_ = lo; if (b_ > hi) b_ = hi; \
                                if (b_ > a_) draw_chain_wire_h(fb, a_, y, b_ - a_, c); } while (0)
    WIRE(off - (wide ? 8 : 10), off + split_x, ly[0], wire);
    WIRE(off + mix_x, off + span + (wide ? 8 : 10), ly[0], wire);
    for (int l = 1; l <= 2; l++) WIRE(off + split_x, off + mix_x, ly[l], wr);
#undef WIRE
    if (off + split_x >= lo && off + split_x < hi) draw_chain_wire_v(fb, off + split_x, ly[1], ly[2] - ly[1] + 1, wr);
    if (off + mix_x >= lo && off + mix_x < hi) draw_chain_wire_v(fb, off + mix_x, ly[1], ly[2] - ly[1] + 1, wr);
    if (!wide || !scroll) fb_draw_text(fb, off - (wide ? 18 : 24), ly[0] - 4, "IN", t->muted, 1);
    if (!wide) fb_draw_text(fb, off + span + 12, ly[0] - 4, "OUT", t->muted, 1);

    for (int i = 0; i < n; i++) {
        int bx = off + it[i].x, y = ly[it[i].lane];
        if (bx < lo - 1 || bx + it[i].w > hi + 1) continue;
        if (it[i].idx == SI_ADD) {
            fb_fill_rect(fb, bx, y - 18, it[i].w, 36, t->bg);
            draw_add_tile(fb, bx, y - 18, it[i].w, 36, it[i].sel, t);
        } else
            draw_tile(fb, bx, y - th / 2, tw, th, it[i].idx == SI_SPLIT ? &st->split_block : &st->blocks[it[i].idx],
                      it[i].sel, it[i].lane > 0 && !st->split_active, st, t);
    }
    if (wide) draw_scroll_hints(fb, scroll, span - vw, ly[0], t);
}

UI_CUSTOM_FN static void draw_inspector_msg(uint16_t *fb, const ui_custom_theme_t *t, uint16_t stripe_col,
                                            const char *title, const char *badge, const char *desc)
{
    (void)desc;
    title = ui_case(title);
    badge = ui_case(badge);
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

    const char *st_txt = ui_case(sel->empty ? "EMPTY" : sel->active ? "ON" : "BYPASS");
    char move_badge[12];
    if (st->moving_block && st->move_total > 0u) {
        char *mo = c_put(move_badge, sel->lane == 1u ? "A " : sel->lane == 2u ? "B " : ui_case("POS "));
        mo = c_put_u(mo, st->move_pos);
        *mo++ = '/';
        c_put_u(mo, st->move_total);
        st_txt = move_badge;
    }
    int st_w = fb_measure_aa(st_txt, &font_small) + 12;
    if (st_w < 32) st_w = 32;
    int st_x = UI_CUSTOM_W - 14 - st_w;

    char *o = c_put(buf, st->moving_block ? ui_case("MOVING ") : "");
    o = c_put(o, sel->name);
    if (!st->moving_block && sel->model[0]) {
        o = c_put(o, "  ");
        c_put(o, sel->model);
    }
    int ty = st->moving_block ? 201 : 200, th = st->moving_block ? 16 : 32;
    fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(ty, th, &font_small), buf,
                   st->moving_block ? t->accent : t->text, &font_small, st_x - 22);
    if (st->moving_block)
        fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(215, 16, &font_small),
                       ui_case(st->is_tiny_stomp ? "PRESS: DROP   HOLD: CANCEL" : "PRESS: DROP   HOME: CANCEL"),
                       t->text, &font_small, st_x - 22);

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

    /* 1. Top Bar (y = 0..29, h = 30): [<< / ≡] CHAIN   DSP XX%   BT USB BAT% */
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

    const char *mstr = cur_style == UI_CSTYLE_STOCK ? "Chain" : ui_case("CHAIN");
    fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 29, &font_small), mstr, t->accent, &font_small);
    lx += fb_measure_aa(mstr, &font_small) + 7;
    if (st->preset_edited && st->edited_word)
        fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 29, &font_small),
                   st->edited_txt[0] == 'S' ? "Saved" : cur_style == UI_CSTYLE_STOCK ? "Edited" : ui_case("EDITED"), t->muted, &font_small);
    else if (cur_style != UI_CSTYLE_STOCK)
        draw_playing(fb, lx, 9, st->show_dsp ? 132 : 200, st, t);

    if (cur_style != UI_CSTYLE_STOCK && st->show_dsp) draw_dsp_text(fb, 0, st->dsp_load, t, true);
    draw_top_status_right(fb, st, t, cur_style != UI_CSTYLE_BRUTAL);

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
        rx += num_w + 8;

        int right_x = UI_CUSTOM_W - 8;
        int gx = -1, sx = -1;
        if (st->has_preset_page && cur_style < UI_CSTYLE_BRUTAL) {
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
            char *o = c_put(buf, st->name[0] ? st->name : stock ? "No preset" : ui_case("NO PRESET"));
            if (st->preset_edited && !st->edited_word) c_put(o, "*");
            const struct lcd_font *nf = fb_measure_aa(buf, &font_title) <= nm_max - 8 ? &font_title
                                      : fb_measure_aa(buf, &font_body) <= nm_max - 8 ? &font_body : &font_small;
            fb_draw_aa_max(fb, rx + 4, fb_aa_vcenter_y(34, 26, nf), buf, t->text, nf, nm_max - 8);
            if (st->chain_focus == UI_CF_PRESET)
                fb_draw_rrect(fb, 7, 33, rx + nm_max - 7, 28, br, t->accent, 2);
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
                                    sc_short[i], act ? (spick ? ink_on_acc : t->amber) : t->muted, &font_small);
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
    } else if (st->chain_focus == UI_CF_GEAR) {
        draw_inspector_msg(fb, t, t->accent, "PRESET SETTINGS", "OPT", "");
    } else if (st->chain_focus == UI_CF_SCENE || st->chain_focus == UI_CF_SCENE_PICK) {
        char *o = c_put(buf, "SCENE ");
        *o++ = (char)('1' + (st->active_scene & 3u));
        *o = '\0';
        if (st->scene_name[st->active_scene & 3u][0] != 'S' || st->scene_name[st->active_scene & 3u][5] != ' ')
            c_put(c_put(c_put(buf, ui_case(buf)), "  "), st->scene_name[st->active_scene & 3u]);   /* (it has a name) */
        bool spick = (st->chain_focus == UI_CF_SCENE_PICK);
        draw_inspector_msg(fb, t, t->amber, buf, spick ? "TURN" : "PICK", "");
    } else if (st->chain_focus == UI_CF_MENU) {
        draw_inspector_msg(fb, t, t->accent,
                           st->is_perf_mode ? "BACK TO PERFORMANCE" : "QUICK MENU",
                           st->is_perf_mode ? "PERF" : "MENU", "");
    } else if (st->chain_focus == UI_CF_ADD0 || st->chain_focus == UI_CF_ADD ||
               st->chain_focus == UI_CF_ADDA || st->chain_focus == UI_CF_ADDB) {
        draw_inspector_msg(fb, t, t->accent, st->chain_focus == UI_CF_ADDA ? "ADD BLOCK TO ROW A"
                           : st->chain_focus == UI_CF_ADDB ? "ADD BLOCK TO ROW B" : "ADD BLOCK", "ADD +", "");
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
    draw_overlays(fb, st, t, 199);
}

/* ---- RGB565 Modal & Transient Overlays (pure integer arithmetic, zero heap) -------------------- */
UI_CUSTOM_COLD void ui_draw_floating_menu(uint16_t *fb, const ui_custom_home_state_t *st,
                                          const ui_custom_theme_t *t)
{
    static const char *const UI_CUSTOM_RO items[UI_CUSTOM_MENU_ITEMS] = {   /* (in main.c g_menu's order) */
        "SETTINGS", "TUNER", "LOOPER", "DRUM MACHINE", "COMPARE WITH SAVED",
        "SAVE PRESET", "PRESET OPTIONS", "HOME VIEW", "MIXER", "GLOBAL EQ"
    };
    fb_dim_screen(fb, t->is_light);

    const int mx = 26, my = 10, mw = 268, mh = 220;
    fb_rbox_aa(fb, mx, my, mw, mh, 6, t->bg);              /* (nothing shows through) */
    fb_card_box(fb, mx, my, mw, mh, 6, t->surface, t->accent, 2);

    fb_draw_aa(fb, mx + 10, fb_aa_vcenter_y(my + 2, 20, &font_small), ui_case("QUICK MENU"), t->accent, &font_small);
    const char *hw = ui_case(st->is_tiny_stomp ? "TINY" : "DUAL");
    fb_card_box(fb, mx + mw - 50, my + 4, 40, 16, 3, t->surface2, t->border, 1);
    fb_draw_aa_centered(fb, mx + mw - 30, fb_aa_vcenter_y(my + 4, 16, &font_small), hw, t->muted, &font_small);
    fb_hline(fb, mx + 6, my + 23, mw - 12, t->border);

    for (int i = 0; i < UI_CUSTOM_MENU_ITEMS; i++) {
        int rx = mx + 8;
        int ry = my + 25 + i * 17 + (i >= 5 ? 4 : 0) + (i >= 8 ? 4 : 0);
        int rw = mw - 16;
        int rh = 16;
        bool sel = ((int)st->menu_idx == i);

        if (i == 5 || i == 8) fb_hline(fb, mx + 12, ry - 3, mw - 24, t->border);

        if (sel) {
            fb_card_box(fb, rx, ry, rw, rh, 4, t->surface2, t->accent, 1);
            fb_fill_rect(fb, rx + 1, ry + 3, 2, rh - 6, t->accent);
        }
        fb_draw_aa(fb, rx + 8, fb_aa_vcenter_y(ry, rh, &font_small), ui_case(items[i]),
                   sel ? t->text : t->muted, &font_small);

        const char *pill = st->menu_pills[i];
        if (pill[0]) {
            int pw = fb_measure_aa(pill, &font_small);
            int px = rx + rw - pw - 8;
            fb_draw_aa(fb, px, fb_aa_vcenter_y(ry, rh, &font_small),
                       pill, sel ? t->accent : t->muted, &font_small);
        }
    }

    fb_hline(fb, mx + 6, my + mh - 19, mw - 12, t->border);
    fb_draw_aa_centered(fb, mx + mw / 2, fb_aa_vcenter_y(my + mh - 18, 17, &font_small),
                        ui_case(st->is_tiny_stomp ? "PRESS: OPEN    HOLD: BACK" : "PRESS: OPEN    HOME: BACK"),
                        t->muted, &font_small);
}

/* A message (pct < 0) or a hold's progress (0..100) on a strip at the bottom: what is above stays as it is */
UI_CUSTOM_COLD void ui_draw_strip(uint16_t *fb, const ui_custom_theme_t *t, int y, const char *txt, uint8_t level, int pct)
{
    txt = ui_case(txt);
    const int x = 6, w = UI_CUSTOM_W - 12, h = 236 - y;
    uint16_t c = level == UI_CTOAST_GREEN ? t->green : level == UI_CTOAST_AMBER ? t->amber
               : level == UI_CTOAST_RED ? t->red : level == UI_CTOAST_MUTED ? t->muted : t->accent;
    int r = cur_style == UI_CSTYLE_BRUTAL ? 0 : cur_style >= UI_CSTYLE_SOFT ? 9 : 4;
    fb_rframe_aa(fb, x, y, w, h, r, 2, c, t->surface2);
    if (pct >= 0) {
        int fw = (w - 116) * (pct > 100 ? 100 : pct) / 100;
        fb_fill_rect(fb, x + 106, y + h / 2 - 4, w - 116, 8, t->bg);
        fb_fill_rect(fb, x + 106, y + h / 2 - 4, fw, 8, c);
        fb_draw_aa_max(fb, x + 10, fb_aa_vcenter_y(y, h, &font_small), txt, t->text, &font_small, 96);
        return;
    }
    if (fb_measure_aa(txt, &font_small) <= w - 20)
        fb_draw_aa_centered(fb, x + w / 2, fb_aa_vcenter_y(y, h, &font_small), txt, t->text, &font_small);
    else
        fb_draw_text_max(fb, x + 8, y + h / 2 - 3, txt, t->text, 1, w - 14);
}

/* (y: the strip's top, over the footswitches or the block's line) */
UI_CUSTOM_COLD static void draw_overlays(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y)
{
    if (st->menu_open) ui_draw_floating_menu(fb, st, t);
    if (st->hold_pct) ui_draw_strip(fb, t, y, st->hold_label, UI_CTOAST_ACCENT, st->hold_pct);
    else if (st->popup_text[0]) ui_draw_strip(fb, t, y, st->popup_text, st->popup_level, -1);
    if (cur_style == UI_CSTYLE_GHIBLI && !t->is_light) fb_scanlines(fb);
}

UI_CUSTOM_COLD uint16_t *ui_custom_framebuffer(void)
{
    return custom_fb;
}

/* the bands in the mask to the screen, neighbours together */
UI_CUSTOM_COLD static void flush_bands(uint32_t mask)
{
    for (int b = 0; b < NBANDS; b++) {
        int e = b;
        while (e < NBANDS && (mask >> e & 1u)) e++;
        if (e > b) lcd_blit(b * LCD_BAND, (e - b) * LCD_BAND, custom_fb + b * LCD_BAND * UI_CUSTOM_W);
        b = e;
    }
}

/* All of it: for what draws without ui_custom_pass (the next frame is then drawn in full) */
UI_CUSTOM_COLD void ui_custom_flush(void)
{
    flush_bands(ALL_BANDS);
    bands_stale = true;
}

/* A frame: for (int p = 0; ui_custom_pass(p, force_full); p++) render(); */
UI_CUSTOM_COLD bool ui_custom_pass(int pass, bool force_full)
{
    if (pass == 0) {
        dry = true;
        for (int b = 0; b < NBANDS; b++) band_now[b] = 1u + cur_style;
        return true;
    }
    dry = false;
    if (pass == 1) {
        uint32_t m = 0;
        for (int b = 0; b < NBANDS; b++) {
            if (band_now[b] != band_drawn[b]) m |= 1u << b;
            band_drawn[b] = band_now[b];
        }
        draw_mask = force_full || bands_stale ? ALL_BANDS : m;
        bands_stale = false;
        if (draw_mask) return true;
    } else {
#ifdef UI_CUSTOM_CHECK
        static uint16_t part[UI_CUSTOM_W * UI_CUSTOM_H];
        if (pass == 2) {                                   /* (once more, in full) */
            for (int i = 0; i < UI_CUSTOM_W * UI_CUSTOM_H; i++) part[i] = custom_fb[i];
            flush_bands(draw_mask);
            draw_mask = ALL_BANDS;
            return true;
        }
        for (int i = 0; i < UI_CUSTOM_W * UI_CUSTOM_H; i++)
            if (part[i] != custom_fb[i]) { ui_custom_check_failed(i % UI_CUSTOM_W, i / UI_CUSTOM_W); break; }
#else
        flush_bands(draw_mask);
#endif
    }
    draw_mask = ALL_BANDS;
    return false;
}

UI_CUSTOM_COLD void ui_custom_present(const ui_custom_home_state_t *st, bool force_full)
{
    const ui_custom_theme_t *t = ui_custom_get_theme(st->theme_idx);
    for (int p = 0; ui_custom_pass(p, force_full); p++) {
        if (st->chain_view)
            ui_render_chain_view(custom_fb, st, t);
        else
            ui_render_performance_home(custom_fb, st, t);
    }
}

UI_CUSTOM_COLD void ui_custom_qsave_present(uint8_t sel, int n, int slot, const char *name, uint8_t theme_idx)
{
    const ui_custom_theme_t *t = ui_custom_get_theme(theme_idx);
    uint16_t *fb = custom_fb;
    uint16_t ink_on_acc = (t->is_light && t->is_mono) ? t->surface
                        : (t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg);
    char buf[24];
    fb_dim_screen(fb, t->is_light);
    int r = cur_style == UI_CSTYLE_BRUTAL ? 0 : cur_style >= UI_CSTYLE_SOFT ? 12 : 6;
    const int mx = 40, mw = 240, mh = n == 2 ? 106 : 56 + 28 * n, my = (UI_CUSTOM_H - mh) / 2;
    fb_rbox_aa(fb, mx, my, mw, mh, r, t->bg);
    fb_card_box(fb, mx, my, mw, mh, r, t->surface, t->accent, 2);
    if (n == 2) c_put(c_put_pad2(c_put(buf, "Overwrite P"), (uint32_t)(slot + 1)), "?");   /* (the quick save) */
    else c_put_pad2(c_put(buf, ui_case("SAVE PRESET ")), (uint32_t)(slot + 1));
    fb_draw_aa_centered(fb, 160, my + 8, buf, t->accent, &font_small);
    if (name && name[0])
        fb_draw_aa_max(fb, mx + (fb_measure_aa(name, &font_body) < mw - 24 ? (mw - fb_measure_aa(name, &font_body)) / 2 : 12),
                       my + 25, name, t->text, &font_body, mw - 24);
    static const char *const UI_CUSTOM_RO lbl[6] = {"SAVE", "SAVE AS...", "DISCARD CHANGES", "CANCEL", "YES", "NO"};
    for (int i = 0; i < n; i++) {
        int by = my + (n == 2 ? 66 : 52 + i * 28), bw = n == 2 ? 98 : mw - 28, bx = mx + 14 + (n == 2 ? i * 114 : 0);
        bool act = sel == (uint8_t)i;
        fb_card_box(fb, bx, by, bw, 24, r ? 5 : 0, act ? t->accent : t->surface2, act ? t->accent : t->border, 1);
        fb_draw_aa_centered(fb, bx + bw / 2, fb_aa_vcenter_y(by, 24, &font_small),
                            ui_case(lbl[n == 2 ? 4 + i : i == 2 && n == 3 ? 3 : i]), act ? ink_on_acc : t->text, &font_small);
    }
    ui_custom_flush();
}

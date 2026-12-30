/* A shell's file, checked (shell_file.h) */
#include "shell_file.h"
#include "rt.h"

#ifdef FXMODS_NO_COLD                                      /* (harness/qemu_modfx has no such section) */
#define COLD
#else
#define COLD __attribute__((section(".res.code"), noinline))   /* the main loop's: in flash */
#endif

COLD int shell_file_check(const uint8_t *f, uint32_t size, struct oss_header *h)
{
    if (size < sizeof *h) return SHELL_FILE_NONE;
    __builtin_memcpy(h, f, sizeof *h);
    if (h->magic != OSS_MAGIC) return SHELL_FILE_NONE;
    if (h->format != OSS_FORMAT || h->abi != OSS_ABI)
        return h->format > OSS_FORMAT || (h->format == OSS_FORMAT && h->abi > OSS_ABI) ? SHELL_FILE_NEWER : SHELL_FILE_OLDER;
    if (h->file_size != size) return SHELL_FILE_LENGTH;
    if (crc32_image(f, size, 12) != h->crc) return SHELL_FILE_DAMAGED;
    if (h->nsettings > OSS_MAX_SET || h->nlabels > OSS_MAX_LABELS || h->code_size > (1u << 24) || h->data_size > (1u << 24) ||
        h->bss_size > (1u << 24) || h->arena > (1u << 24) || h->stack > (1u << 24) || h->nreloc > (1u << 20) ||
        ((h->code_size | h->data_size | h->stack) & 7u) || h->stack < 512u || !(h->entry & 1u) || h->entry >= h->code_size ||
        SHELL_CODE_AT(h) + h->code_size + h->data_size + 4u * h->nreloc != size) return SHELL_FILE_WRONG;
    uint32_t labels = 0;
    for (uint32_t i = 0; i < h->nsettings; i++) {
        struct oss_setting s;
        __builtin_memcpy(&s, f + sizeof *h + sizeof s * i, sizeof s);
        if (!s.name[0] || s.type > OSS_NUMBER || s.def < s.lo || s.def > s.hi || (s.type == OSS_NUMBER && s.step < 1) ||
            (s.type == OSS_SWITCH && (s.lo != 0 || s.hi != 1)) ||
            (s.type == OSS_LIST ? !s.nlabels || s.lo != 0 || s.hi != s.nlabels - 1 : s.nlabels != 0)) return SHELL_FILE_WRONG;
        if (s.key == 0xFFFFFFFFu) return SHELL_FILE_WRONG;  /* (the pedal's own: shellval.h SHV_STATE) */
        for (uint32_t j = 0; j < i; j++) {
            struct oss_setting o;
            __builtin_memcpy(&o, f + sizeof *h + sizeof o * j, sizeof o);
            if (o.key == s.key) return SHELL_FILE_WRONG;
        }
        labels += s.nlabels;
    }
    return labels == h->nlabels ? SHELL_FILE_OK : SHELL_FILE_WRONG;
}

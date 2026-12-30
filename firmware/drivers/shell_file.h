/* A shell's file (.osshell, sdk/shell/osshell_abi.h): is it whole and does it make sense. For the loader (shell.c) and the
 * store (shellstore.c), which don't need each other: the store is in every firmware, the loader only where shells run. */
#pragma once
#include <stdint.h>
#include "../sdk/shell/osshell_abi.h"

enum { SHELL_FILE_OK = 0, SHELL_FILE_NONE, SHELL_FILE_OLDER, SHELL_FILE_NEWER, SHELL_FILE_LENGTH, SHELL_FILE_DAMAGED, SHELL_FILE_WRONG };
#define SHELL_LABELS_AT(h) ((uint32_t)sizeof(struct oss_header) + (uint32_t)sizeof(struct oss_setting) * (h)->nsettings)
#define SHELL_CODE_AT(h)   ((SHELL_LABELS_AT(h) + 16u * (h)->nlabels + 31u) & ~31u)

/* f[0..size), any alignment; h: a copy of its header. SHELL_FILE_*: NONE no shell at all, OLDER / NEWER made for another
 * firmware (OSS_FORMAT, OSS_ABI), WRONG its parts, settings or labels don't add up */
int shell_file_check(const uint8_t *f, uint32_t size, struct oss_header *h);

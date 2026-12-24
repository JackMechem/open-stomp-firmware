#pragma once
#include <stdint.h>
uint32_t unlz(const uint8_t *s, uint32_t zn, uint8_t *d, uint32_t n);   /* n bytes to d out of the zn in s: n, or 0 */

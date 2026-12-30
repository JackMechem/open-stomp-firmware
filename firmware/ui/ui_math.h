/* A dial's arithmetic, for ui.c (the original interface's dials) and ui_home_custom.c: no libm. The firmware has it once
 * (ui.c: UM_HERE); the drawing by itself (OSS_SHELL) and a desktop build have their own copies */
#pragma once
#include <stdint.h>
#if defined(__arm__) && !defined(OS_SIM) && !defined(OSS_SHELL)
#define UM_FN __attribute__((section(".res.code"), noinline))
float um_sqrt(float x);
float um_atan2(float y, float x);
float um_sin(float a);
int um_cov16(float c);
int um_round(float f);
#else
#define UM_FN __attribute__((unused)) static
#define UM_HERE
#endif

#ifdef UM_HERE
UM_FN float um_sqrt(float x)                               /* (a guess from the bits, two Newton steps) */
{
    if (x <= 0) return 0;
    union { float f; uint32_t i; } u = {x};
    u.i = 0x1fbd1df5u + (u.i >> 1);
    float r = u.f;
    r = 0.5f * (r + x / r);
    return 0.5f * (r + x / r);
}
UM_FN float um_atan2(float y, float x)                      /* (about 1e-5 rad) */
{
    float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    if (mx == 0) return 0;
    float a = mn / mx, q = a * a, r = ((-0.0464964749f * q + 0.15931422f) * q - 0.327622764f) * q * a + a;
    if (ay > ax) r = 1.57079637f - r;
    if (x < 0) r = 3.14159274f - r;
    return y < 0 ? -r : r;
}
UM_FN float um_sin(float a)                                 /* (about 1e-3) */
{
    while (a > 3.14159274f) a -= 6.28318548f;
    while (a < -3.14159274f) a += 6.28318548f;
    float y = 1.27323954f * a - 0.405284735f * a * (a < 0 ? -a : a);
    return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}
UM_FN int um_cov16(float c) { return c <= 0 ? 0 : c >= 1 ? 16 : (int)(c * 16.0f + 0.5f); }
UM_FN int um_round(float f) { return f >= 0 ? (int)(f + 0.5f) : -(int)(-f + 0.5f); }
#endif

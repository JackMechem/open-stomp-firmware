/* Accuracy of dsp/os_math.h against libm over the ranges the DSP uses. */
#include <cmath>
#include <cstdio>
#include "os_math.h"
int main()
{
    double e1 = 0, e2 = 0;
    for (float x = -20.0f; x <= 20.0f; x += 0.001f) { double r = std::exp2((double)x); e1 = std::fmax(e1, std::fabs(osm::exp2(x) - r) / r); }
    for (float x = -7.0f; x <= 7.0f; x += 0.0001f) { e2 = std::fmax(e2, std::fabs(osm::sin(x) - std::sin((double)x))); e2 = std::fmax(e2, std::fabs(osm::cos(x) - std::cos((double)x))); }
    double e3 = 0;
    for (float x = 1e-6f; x < 1e6f; x *= 1.0007f) e3 = std::fmax(e3, std::fabs(osm::log2(x) - std::log2((double)x)));
    printf("exp2 max rel error %.2e (-20..20), sin/cos max abs error %.2e (-7..7), log2 max abs error %.2e (1e-6..1e6)\n",
           e1, e2, e3);
    return (e1 < 1e-5 && e2 < 1e-6) ? 0 : 1;
}

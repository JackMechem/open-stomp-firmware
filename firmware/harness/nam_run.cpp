/* Run raw mono float32 (48 kHz, little-endian) through the firmware NAM engine.
 *   nam_run model.osnam in.f32 out.f32 [block=32] */
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "nam_a2.h"

static std::vector<char> slurp(const char *p)
{
    FILE *f = fopen(p, "rb");
    if (!f) { perror(p); exit(1); }
    std::vector<char> b;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
    fclose(f);
    return b;
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: nam_run model.osnam in.f32 out.f32 [block]\n"); return 2; }
    auto blob = slurp(argv[1]);
    int r = nam_load(blob.data(), blob.size());
    if (r) { fprintf(stderr, "nam_load failed: %d\n", r); return 1; }
    auto raw = slurp(argv[2]);
    size_t n = raw.size() / 4;
    const float *x = reinterpret_cast<const float *>(raw.data());
    std::vector<float> y(n);
    int block = argc > 4 ? atoi(argv[4]) : 32;
    for (size_t i = 0; i < n; i += block) nam_process(x + i, y.data() + i, (int)(n - i < (size_t)block ? n - i : block));
    FILE *f = fopen(argv[3], "wb");
    fwrite(y.data(), 4, n, f);
    fclose(f);
    printf("%s: C=%d layers=%d, %zu samples, history %u floats\n", nam_name(), nam_channels(), nam_layers(), n, nam_ring_floats());
    return 0;
}

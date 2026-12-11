# DSP

Hardware-independent C++ (C interface in `os_dsp.h`), built for the pedal (`make`) and for the desktop
harness (`harness/`). No allocation, no hardware access; float, mono, blocks of up to 64 frames.

- `os_dsp.cpp`: DC block (DaisySP, 1.6 Hz) → drive (4x oversampled asymmetric soft clipper,
  CMSIS-DSP polyphase FIR) → tone (RBJ low-pass via CMSIS biquad) → mix → bypass crossfade → level
  → peak limiter (unity below -1 dBFS). DaisySP's Limiter was dropped: its soft-limit curve
  compresses well below full scale (bypass lost 0.8 dB at -5 dBFS).
- `os4_fir.h`: generated with `scipy.signal.firwin(160, 20500, window=('kaiser', 9.0), fs=192000)`.

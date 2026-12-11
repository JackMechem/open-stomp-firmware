# The pedal in a web browser

The firmware itself (apps/v7-ui/main.c, the UI, presets, slots, the DSP code), built for WebAssembly with Emscripten,
on stand-ins for the hardware (sim.c). It is the "Try it" page of the website: the screen, the knob, the buttons and
the footswitches of a full Dual Stomp, with no sound.

    cd firmware
    nix shell nixpkgs#emscripten -c sh sim/build.sh build-sim        # build-sim/pedal.js, pedal.wasm
    nix develop -c sh -c 'make OUT=build build/v7-ui.bin && python3 -I ../tools/demo_flash.py build-sim/demo-flash.bin'
    sh sim/publish.sh build-sim ~/Projects/open-stomp-site               # into the website, with demo.json

- **The hardware is at register level.** With `OS_SIM`, include/rt.h's `REG32` is `sim_reg()`: the page's buttons pull
  their GPIO inputs low, the knob steps its encoder pins, and the firmware's own debounce, holds and double presses read
  them in the input tick its audio interrupt would run (here 1500 times a second, from `usb_task`). The lights are the
  outputs it drives, counted on every tick. The ARM build doesn't change (`rt.h`'s helpers compile to the same code:
  the update file is byte-for-byte the same).
- **No audio.** The DSP code is linked and the presets load into it, but it never runs; the DSP load shown is the
  overload guard's own block costs (sim_main.c). No USB, no Bluetooth: `sim_send()` takes the USB text commands.
- **The flash** is 16 MB of memory, filled by the page from demo-flash.bin (tools/demo_flash.py: the user guide's
  presets and made-up model names, made by the firmware in the emulator). Nothing is kept: a reload starts again.
- The page (open-stomp-site, .vitepress/theme/PedalDemo.vue) loads pedal.js, puts the flash in, calls `main()`.
  Emscripten's Asyncify lets `main()`'s endless loop give the browser its turn at `usb_task`.

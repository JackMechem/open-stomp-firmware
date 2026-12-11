# Charging while connected to a computer

Question: the pedal charges on a wall charger, or when off on a computer, but not when on and connected to a
computer. Is that firmware?

**Answer [H, strong]: yes.** Both apps drive an output pin (GPIO2 pin 15) whose logic is exactly "external
power present AND no USB host connection". The battery code uses the same condition to decide whether the pedal is
"charging". The hardware function of the pin hasn't been confirmed on the board.

## The pin logic

master `FUN_00007892` (called from the main loop), jme3 `FUN_0000218a` (identical):

```c
if (state->ext_power == 0            // +0x56, see below
    || plug_in_timer != 0            // 0x20026aec+0x5c (master) / 0x20026190+0x5c (jme3)
    || usb_host_connected != 0)      // 0x200283f4 (master) / 0x20015e24 (jme3)
    GPIO2->DR_SET   = 1 << 15;       // 0x401BC084
else
    GPIO2->DR_CLEAR = 1 << 15;       // 0x401BC088
```

- GPIO2 pin 15 is set up as an output, initially high (`FUN_0000c500`, config 0x101).
- So the pin is **low only when external power is present, the plug-in timer has expired, and no computer is
  connected**. That matches the observed behaviour exactly, assuming low = charge enabled. With the pedal off
  nothing drives the pin, so the charger's default applies, and it charges.

## The inputs

- **`usb_host_connected`** (`0x200283f4`) is written in the USB EHCI interrupt handler (master ~line 23579) from
  PORTSC1 (`USB1 + 0x184`): `= PORTSC & 1` (CCS, connect status) when the port-speed bits 26–27 are non-zero,
  otherwise 0. `0x200283f8` holds the raw CCS bit.
- **`ext_power`** (`state + 0x56`) is set by master `FUN_0000093a`. It turns 1 when debounced input GPIO2 pin 20
  stays high (probably VBUS / charger power-good) or from the USB CCS bit. On each 0→1 change it starts
  `plug_in_timer` = 0x23280 = 144000.
- **`plug_in_timer`** counts down by 8 per 8-sample audio block at 48 kHz → **3 s**. That gives a computer time
  to enumerate before the pin goes low.

## The battery code agrees

master `FUN_0000e730`:
- `FUN_0000e7c4` averages 256 ADC samples into a battery percentage (`0x2001a21c + 1`).
- `charging = (ext_power == 1 && usb_host_connected == 0)` → `0x2001a21c + 4`.
- If the level is below 4 % and it isn't charging, the pedal shows the low-battery screen (menu 0xE), then after a
  countdown of 0x15F900 (~30 s) sets `+0x85 = 1` → the power-off path in `FUN_00007892` (clears GPIO2 pin 8, the
  power hold, and spins).
- Side effect: **on a computer with a nearly flat battery, the pedal will power itself off** even though it's
  plugged in.

## Consequences

- A powered hub or Y-cable **won't** help: the data connection alone blocks charging.
- A charge-only cable or USB data blocker should charge with the pedal on, but you lose USB MIDI and audio.
  BLE MIDI (the Wireless setting) still works for editing.
- A firmware patch is possible: drop the `usb_host_connected` term from the pin condition in both apps (and
  from the `charging` flag, so the auto power-off doesn't trigger). Risk: the charger may then draw more
  than a computer port allows (500 mA USB 2 / 900 mA USB 3) on top of the pedal's own load. That depends on the
  charger IC's input-current limit, which is still unidentified. SORAN's 3 s wait-for-enumeration suggests the
  USB power budget is the reason this logic exists.

## Unconfirmed

- The pin's hardware function. Confirm by tracing GPIO2_IO15's pad (the IOMUXC mux for GPIO2_IO15) on the board
  to the charger IC's CE/EN/ISET pin, or by the data-blocker test above.
- Pin 20 as VBUS detect.
- Which charger IC.

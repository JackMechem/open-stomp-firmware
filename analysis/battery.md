# Battery level and charging (stock), and what the custom firmware does

See also `charging_report.md` (the charge-enable pin and why a computer stops charging).

## Battery level (stock master)

- **Input: ADC1 IN2.** `FUN_0000e40c` sets up ADC_ETC trigger 0 with a chain of three: chain 0 = IN1 (master
  knob), **chain 1 = IN2**, chain 2 = IN3. `FUN_0000e56e` reads `ADC_ETC + 0x28` (TRIG0 RESULT_1_0) and stores
  `(result1 >> 4)`, the 12-bit chain-1 result scaled to 8 bits, at `0x2001a1e0 + 4`. That value goes to
  `FUN_0000e730` → `FUN_0000e7c4`. (This is why IN2 "doesn't move" as a knob on the Lite.)
- `FUN_0000e7c4`: a 256-entry ring of those 8-bit samples, averaged (x 1/256), then `FUN_0000e848` maps the
  average to a percentage through the float table at image `0x2FB04` ({ADC, %, V} x 9):

  | ADC (8-bit) | 178 | 183 | 189 | 195 | 200 | 206 | 211 | 217 | 220 |
  |---|---|---|---|---|---|---|---|---|---|
  | level % | 0 | 1 | 2 | 3 | 8 | 35 | 61 | 75 | 100 |
  | battery V | 3.3 | 3.4 | 3.5 | 3.6 | 3.7 | 3.8 | 3.9 | 4.0 | 4.1 |

  Linear between points, clamped (below 178 → 0, above 220 → 100), truncated to an integer → `0x2001a21c + 1`.
  The V column implies a divider of about 1.44 (178/255 x 3.3 V = 2.30 V at the pin for 3.3 V).
- The level shown (`+2`) moves 1 % toward the measured level every 0x23280 samples (3 s).
- `charging` (`+4`) = ext_power and no USB host. Below 4 % and not charging: low-battery screen (menu 0xE),
  then power-off after ~30 s.
- Stock does not compensate for charging: the voltage under charge reads high, so the level reads high while
  charging and drops a little when the charger is unplugged.

## Charge-enable pin at boot

The boot program's GPIO setup (first stage, `GPIO_PinInit` calls around `0x60002b60`) configures
**GPIO2_15 as an output, initially high** (config `{1, 1, 0}` at `0x60005370`), GPIO2_8 as an output
high (the power hold), and GPIO2_20 as an input. Under stock's logic high = charger off. **So before v19
the custom firmware never charged while it was running** (it never touched GPIO2_15).

## v19 on hardware: stuck at 100 % (fixed in v19b)

v19 read a constant `bat_adc=238.0` (no noise at all), on USB and on battery alike. Cause: stock's
`FUN_0000c996` sets GPIO_AD_B0_12..14 (ADC1 IN1..IN3) to mux ALT5 and **pad 0xB0 (keeper off)** before
using the ADC (live stock dump, `logs/regs-stock-audio.txt`: `0x401f82dc..e4 = 0xb0`); the boot program
doesn't touch them, so under the custom firmware they stay at the reset pad value 0x10B0 (keeper on). The
keeper held the battery divider's high-impedance node; the master knob (a low-impedance pot) never showed it.
v19b's `adc_init` does what stock does. Also, the voltage shown now extends past the table's ends
(stock's average slope), so an off-table reading is visible instead of clamping at 4.10 V.

## v19b on hardware: works; charging reads high (v19c)

v19b reads 3.80 V / 35 % off charge (computer, charging paused). With Charge from computer on, the reading
jumped to 3.93 V / 65 % within 10 s and then stayed flat: the voltage rise from charge current through
the cell's resistance, not stored charge (stock's curve turns 0.13 V into +30 % here). The size of the step
suggests a fairly high charge current; whether that is within a computer port's limit is still unknown.
v19c: when charging starts or stops the average restarts; while charging the level shown only rises, at
most 1 % a minute; for 2 minutes after charging it may fall but not rise (the voltage relaxing).

## Custom firmware (v19, `firmware/drivers/power.c`, `include/battery.h`)

- Battery: ADC1 IN2 read in software at 100 Hz, 8-bit samples (`>> 4`) like stock, 128-sample ring
  (1.28 s), stock's table. The level shown starts at the first full average, then moves 1 % per 3 s.
  `include/battery.h` matches stock's `FUN_0000e848` for every input 160.0..230.0 in 0.1 steps (two ±1 %
  float-rounding differences exactly at table points).
- USB power: `USB_ANALOG_USB1_VBUS_DETECT_STAT` (`0x400D81C0`) bit 3 VBUS_VALID, or a computer on the port.
  (Stock uses debounced GPIO2_20; it reads high permanently on the Lite while on USB, so its meaning without
  USB is still unknown; the status line reports it as `gpio2_20=` to find out.)
- Computer: PORTSC1 CCS (stock's signal) or TinyUSB mounted.
- Charger: GPIO2_15 low when USB power has been present for 3 s and no computer is connected, as stock.
  The **Settings > Charge from computer** switch (default off; saved in flash at `0xF59000`) drops the
  "no computer" condition. That is the untested part: the charger plus the pedal may draw more than a
  computer port allows (see charging_report.md).
- UI: footer shows "USB" (computer connected), a bolt (charging), the level and a battery icon on every
  page; SYS opens Settings, which also lists battery %, voltage, USB power, computer, charging.
- USB status line: `bat= bat_now= bat_mv= bat_adc= vbus= host= charging= paused= gpio2_20= charge_usb=`.

## To confirm on hardware

1. `bat_adc` on battery is plausible (178..220 for a 3.3..4.1 V cell) and tracks stock's level for the same
   battery (stock shows its level on its own screen).
2. `vbus` follows the cable: 1 on a charger or computer, 0 on battery.
3. On a wall charger, `charging=1` after 3 s, and the battery actually charges (`bat_now` rises over minutes;
   the charge LED, if the pedal has one).
4. On a computer with the setting off: `host=1 paused=1 charging=0`. With it on: `charging=1`.

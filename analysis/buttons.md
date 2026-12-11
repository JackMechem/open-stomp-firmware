# Button mapping (v56)

`firmware/apps/v7-ui/buttons.h`. HOME, SYS, SAVE, G-EQ and the eight module buttons (not the knob, not the
footswitches: Settings > Footswitches) do whatever Settings > Buttons says.

## Actions and their buttons

Each action has one set of buttons, a setting `btn_<name>` whose value is a bit mask: HOME 1, SYS 2, SAVE 4, G-EQ 8,
module button i (Gate 0 .. Reverb 7) 16 << i. 0 = none.

| Action | Key | As the pedal comes |
|---|---|---|
| Back | btn_back | HOME |
| Settings (the Name page: delete a letter) | btn_settings | SYS |
| Save | btn_save | SAVE |
| Global EQ page | btn_geq | G-EQ |
| Home page | btn_home | none |
| Looper (its page, v52..v54) | btn_looper | EQ + Mod |
| Drums (their page) | btn_drums | Delay + Reverb |
| Tuner | btn_tuner | none |
| Tap tempo | btn_tap | none |
| Previous / next preset | btn_prev_pre, btn_next_pre | none |
| Previous / next scene | btn_prev_scn, btn_next_scn | none |
| Footswitch mode (the next in the cycle) | btn_fs_mode | none |
| A block's page (Block buttons: Switch on/off switches it instead) | btn_gate .. btn_rev | its module button |
| A block on / off | btn_on_gate .. btn_on_rev | none |

Back and Settings always have buttons: cleared (USB, the Manager), they get their defaults back, taken from whichever
action had them. The old switches still work: Footswitches > Looper "Footswitch cycle" turns the Looper set off,
Drums > Delay + Reverb buttons "Their blocks only" the Drums set.

## Pressing

A button that is in no set of two or more does its action at once. One that is in such a set waits 80 ms after the
last press, or until one of the waiting buttons is let go, for the rest: the buttons pressed then do their set's
action, or each its own, in the order pressed. A whole set acts as soon as its last button goes down, unless a larger
set contains it (then it waits). So with Gate + Amp = Tuner and Gate + Amp + Cab = Tap tempo, Gate + Amp held 80 ms
opens the tuner and Gate + Amp + Cab taps. In the tuner only Back and Tuner act (they leave it).

## Setting them on the pedal

Settings > Buttons, press a row: it shows "Press buttons...". Press the button or buttons (all down at once, or one
after another before the last is let go); when all are up they are the row's. If another action had exactly those,
the two swap. Turning the knob cancels; pressing it leaves the action without buttons (not Back / Settings). Nothing
in 15 s: cancelled. Reset the buttons (last row): as the pedal came.

USB: `btn` (`btn learn=<name>|- back=1 settings=2 ...`), `btn learn <name>|off`, `btn reset`; the sets are ordinary
settings (`btn_tuner 80`). Status line: `btn_learn=`.

## Settings order

Display > Settings order: Most used first (Footswitches, Buttons, Looper, Drums, Tuner, Global EQ, Display, Knob and
lists, Audio, MIDI, MIDI CCs, Bluetooth, USB, Power, Info, Reset) or As before (v55's: Display, Knob and lists,
Buttons, Footswitches, Tuner, Audio, Global EQ, USB, Bluetooth, MIDI, MIDI CCs, Looper, Drums, Power, Info, Reset).

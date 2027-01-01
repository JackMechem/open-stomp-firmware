# Open Stomp shell SDK

A shell decides how the pedal's screens look and are laid out. It is one C++ struct: some settings and one drawing
function per screen. The pedal says what to show, the shell paints it. No heap, no libm, nothing to manage.

![Big Stage: Home, the chain, the presets, the tuner](images/shell-stage.png)
![Dashboard: Home, a block, the EQ, the tuner](images/shell-dashboard.png)

*The two example shells, Big Stage and Dashboard.*

**Status: a draft**, for trying out in the 2.0.0 betas. The interface (`OSS_ABI 0`) may still change until 2.0.0 is
released. A shell built for a beta must then be built again: the pedal and Open Stomp Manager say so.

For players: [Shells](https://open-stomp.dev/firmware/shells). To write sounds instead of screens:
[the effect SDK](../README.md).

```cpp
#include "oss/shell.h"

struct Plain : oss::Shell<Plain> {
    static constexpr oss::Info info = oss::Info{"Plain"}.id("jane.plain").author("Jane");
    oss::Switch tempo{"Show the Tempo", 1, true};

    void home(oss::Canvas &g, const oss_home &h)
    {
        oss::Box all = oss::SCREEN.inset(10);
        g.status(all.cut_top(20), g.t.dim);
        if (tempo) {
            char v[8];
            g.number(v, g.head.bpm);
            g.text(all.cut_bottom(20), v, oss::Title, g.t.dim, oss::Middle);
        }
        g.fit(all, h.name, oss::Huge, g.t.text, oss::Middle, 2);
    }
};
OS_SHELL(Plain)
```

## From nothing to a shell

You need Python with numpy and a C++ compiler; for `build` also the firmware's toolchain (`nix develop` in `firmware/`).

```sh
tools/osshell.py new "Night Drive" --author Jane    # night_drive.h: a Home to start from
tools/osshell.py preview night_drive.h              # night_drive-preview/index.html: every screen it draws
tools/osshell.py info night_drive.h                 # its settings, which screens it draws
tools/osshell.py build night_drive.h                # night_drive.osshell: the file the pedal loads, checked
```

1. `new` writes a shell that works. Open the preview's `index.html` beside your editor.
2. Change the drawing, run `preview` again, reload. It says where text is cut (often fine), and marks with `!` what
   isn't: text over other text or off the screen.
3. Add screens one at a time. The pedal draws the ones you leave out itself, so a shell with only a Home is complete.
4. `build` runs every picture in an emulator of the pedal's sandbox and says what is wrong, with the line it happened on.

Two finished examples, with different layouts: `shells/stage.h` (large type, some screens left to the pedal) and
`shells/dashboard.h` (compact, every screen).

## The preview

It draws about 60 made-up screens, the usual and the awkward: names as long as they get, an empty preset, twelve blocks,
a Split, no model loaded, a low battery, messages, questions, an open menu. Each in these sets:

| Folder | What |
|---|---|
| `lite`, `dual`, `tiny` | the three pedals |
| `light`, `violet` | other themes of the pedal, one of them light |
| `knob` | Home with the knob on each of your stops |
| `setting-1`, `setting-2` ... | each of your settings at its other values |

![Eight of the pictures of Big Stage](images/shell-preview.png)

`sheet-*.png` shows a whole set in one picture. `--only NAME` draws only the pictures with that in their name, or a set.

## The struct

**Info**: the name (up to 23 characters), `.id("author.name")` (small letters, digits, `. _ -`, up to 24: the pedal
keeps your settings by it, so never change it once the shell is out), `.author()` (up to 15), `.version(2)`,
`.only(OSS_TINY_STOMP)` for one model.

**Settings**: up to 12 members, shown in Settings in that order. The number is the setting's key: never give it to
another setting in a later version, or that one gets the old one's value.

```cpp
oss::Switch clock{"Show the Tempo", 1, true};
oss::List side{"Number", 2, {"Left", "Right"}, 0};         // its value: 0, 1 ...
oss::Number round{"Corners", 3, 0, 10, 5, "px"};           // from, to, default, unit, (step)
```

Use them like a `bool` or an `int`. They always have their current value.

**Screens**: write the functions you want, with exactly these parameters.

| Function | The screen | What it gets |
|---|---|---|
| `home` | Home | `const oss_home &`: preset, scenes, blocks, footswitches, levels |
| `chain` | the chain, a block selected | `const oss_home &`; `chain_focus` says what the knob is on |
| `page` | a block's controls, the looper, drums, mixer | `const oss_page &`: `params[nparams]`, `panel` |
| `eq` | an EQ | `const oss_page &`: also its bands and response |
| `rows` | Settings, presets, pickers | `const oss_page &`: `row[nrows]`. Or one by one: `settings`, `presets`, `pick` |
| `name` | typing a name | `const oss_page &`: `text`, `len`, `cursor` |
| `tuner` | the tuner | `const oss_tuner &` |

The first parameter is always `oss::Canvas &g`. `g.head` has what every screen shows: battery, tempo, DSP load.
All the fields, with what they mean, are in `osshell_abi.h`.

**Over every screen**: the SDK draws the menu, messages, a held button and questions for you, in your colours. To draw
your own, write `menu(g)`, `message(g)`, `hold(g)` or `ask(g, const oss_ask &)`.

**theme(oss::Theme &t)** runs before every draw. `t` has the colours of the pedal's theme; change them if you like:

```cpp
void theme(oss::Theme &t) { if (colours == 1) t = oss::make_theme(false, 0x000000, /* ... */); }
```

Use `g.t.bg`, `panel`, `sel`, `accent`, `text`, `dim`, `off`, `track`, `good`, `warn`, `bad` rather than fixed colours,
and the shell follows light and dark themes by itself. A block's colour is chosen for the pedal's theme: with your own
colours use `g.on_card(k.color)` for its icon and text, and `g.tint(k.color)` to fill its tile.

**layout(oss::Layout &l, const oss_home &h)** says where the knob goes on Home:

```cpp
void layout(oss::Layout &l, const oss_home &h)
{
    l.stop(OSS_A_NEXT_STOP, OSS_A_MENU);                   // turning: on to the next stop; pressing: the menu
    at_preset = l.stop(OSS_A_NEXT_STOP, OSS_A_PRESETS);    // pressing: the preset list
    at_scene = l.stop(OSS_A_SCENE, OSS_A_TURN);            // pressing: turning goes through the scenes, until the next press
    at_chain = l.stop(OSS_A_NEXT_STOP, OSS_A_CHAIN);       // pressing: the chain
    l.rows(8);                                             // how many rows (up to 10) and
    l.params(8);                                           // controls (up to 8) a screen of yours shows; 6 if not said
}
```

Put them in the order they have on the screen, left to right and top to bottom. `l.stop` gives a number to compare with
`h.stop` when you draw: **give every stop a clear outline or fill when the knob is on it** (`g.frame`), a new text colour
alone is easy to miss. `OSS_H_STOP_ON`: a stop with `OSS_A_TURN` was pressed; draw that differently. A block's own page:
`OSS_A_BLOCK_1 + i`. The pedal doesn't run every action yet: `enum oss_action` in `osshell_abi.h` says which, and
`osshell.py info` and `build` name stops that use another. Always have a stop that opens the menu. After a few seconds the
knob hides (`h.stop` is `OSS_NO_STOP`); turning it then goes through the presets.

## Drawing

The screen is 320 x 240 pixels. Cut a `Box` into pieces instead of adding up coordinates:

```cpp
oss::Box all = oss::SCREEN.inset(8);
oss::Box top = all.cut_top(20, 6);         // 20 high, and 6 pixels of air under it; `all` is what is left
oss::Box left = all.col(0, 2, 8);          // the first of 2 columns, 8 apart; also row() and cell(i, cols, rows, gap)
```

| Call | What |
|---|---|
| `fill`, `round(box, radius, c)`, `frame`, `fade`, `shade` | boxes |
| `disc`, `ring`, `line`, `triangle`, `curve`, `image` | shapes, with smooth edges |
| `text(box, s, font, c, align)` | one line, in the middle of the box's height; cut with `...` if too long |
| `fit(box, s, largest, c, align, lines)` | the largest font that fits, over up to `lines` lines |
| `para(box, s, font, c)` | as many lines as fit |
| `dial`, `bar`, `meter`, `scrollbar`, `icon`, `battery` | controls |
| `status(box, c)` | battery, Bluetooth, USB, pedal, load, from the right; gives the width it took |
| `number(buffer, value)`, `width(s, font)` | a number as text; how wide text is |
| `percent(buffer, k.dsp)` | a block's share of the DSP as text: `38%`, `2.4%`; empty when there is none to show |

A shell in C against `osshell_abi.h` can also ask for the pixel letters and `OSS_FONT_TINY` (header flag
`OSS_HF_ALL_FONTS`); they take 100 KB of the 640 KB the shell's memory has. The store still allows 96 KB for its own.

Fonts: `Small` (lines of 17 pixels), `Body` (21), `Title` (29), `Big` (40), `Huge` (54), and `Note` (121), which has only
A to G and `-`. Text is ASCII.

`oss::readable(c, background)` makes a colour light or dark enough to read; `oss::ink_on(c)` is black or white text for
a coloured box; `oss::mix(a, b, 64)` puts a quarter of `b` into `a`.

## Rules

**A picture depends on the description and your settings, on nothing else.** Your function runs twice for a draw: first
nothing is painted and the SDK notes what each call would do; then it paints only the parts that differ from the last
draw. So no counters, no random numbers, no changing of members in a drawing function. The `at_...` numbers set in `layout` are fine.
`preview` checks this.

- Draw through the canvas only. There is no way to the display, the sound or the settings.
- No `new`, no libraries, no `double` (`1.5f`, not `1.5`). No arrays over about a kilobyte in a function: the stack is
  measured and small.
- A field you don't know can be 0: 0 always means "not known" or "no". Leave flags you don't know alone.

## The three pedals

| | Dual Stomp Lite | Dual Stomp | Tiny Stomp |
|---|---|---|---|
| Screen | 320 x 240 | the same | the same |
| Buttons | HOME and others | the same | none: only the knob and two footswitches |
| On the screen | | | a menu button and a back button |
| Expression pedal | | built in: `g.head.exp` often says "Vol" | |

On the Tiny Stomp the menu and "back" are reached with the knob, so they must be on the screen, or nobody finds them. Draw them when
`OSS_F_MENU_ICON` is set:

```cpp
if (g.head.flags & OSS_F_MENU_ICON) g.menu_button(top.cut_left(26, 6));   // Home: lit while the knob is on it
g.nav(top);                                                              // every other screen: the menu and Back
```

It also has no lights at its footswitches. `h.fs[i].led` is the colour they would have: show it.

## Speed

The sound always comes first. When a preset uses 80 % of the processor, the shell gets the rest, and a screen takes about
five times as long. `build` prints what each screen costs in instructions; 600,000 are about 1 ms with nothing else running.

- Aim for under 1,500,000 for a whole screen. The examples need 300,000 to 1,100,000.
- Most draws change little (a level meter, the tempo) and cost a tenth of that, without you doing anything.
- Changes are found in cells of 32 x 8 pixels. A meter in a corner of its own is cheaper than one across the screen, and
  things that move are best kept off large smooth shapes.
- Large rings, thick slanted lines and `shade` over the whole screen cost the most; `fill` and `round` nearly nothing.
- A draw that takes longer than 0.3 s on the pedal ends the shell.

Room: 128 KB of code, and 96 KB for your variables and stack together. The examples use 35 and 50 KB of code.

## What the pedal keeps for itself

Sound, presets, saving, MIDI, footswitches and Bluetooth; editing a value and moving the knob; storing your settings;
choosing a shell, the crash screen and update mode. A shell asks for an action from the list, it never changes a value.

A shell runs closed in. If it touches memory that isn't its own or hangs, only the shell is ended, and the sound goes on.

## Installing

In Open Stomp Manager: **Shells > Install from File**, and choose your `.osshell` (USB only). **Use** puts it on the pedal's
screen, and its settings are on the same page. Or from the command line, with the Manager closed:

```sh
tools/oslink.py shell install night_drive.osshell
tools/oslink.py shell use jane.night-drive
```

The USB commands: `analysis/ui-shells.md`. To share a shell, give people the `.osshell` file.

While you try a shell, installing it again restarts it, with its settings kept. If it fails, the original interface comes up
with a message; choose it again to go on. After three failures it is no longer started at power-on. The edit knob held at
power-on starts the original interface.

## The files

`oss/` the SDK, `osshell_abi.h` what the pedal and a shell share, `shells/` the examples, `samples.h` and
`preview.cpp` the preview, `entry.cpp` and `shell.ld` the pedal's build, `test/` the sandbox's test shell.
Tests: `tests/shell_sdk_check.py`, `tests/shell_check.py`.

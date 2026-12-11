# The Home screen

Home is where the pedal starts, and where HOME brings you back to: the preset you're playing and its chain of blocks.

![Home: the preset name, the chain and the footswitch bar](images/home.png)

From top to bottom:

- **Status bar**: the preset number (on other pages, its name too). A preset with unsaved changes shows an orange
  **\*** after its name. On the right: **DSP** load in
  percent (red from 90 %), the drum tempo with a dot on each beat while the drums play, a USB symbol while a computer is
  connected, a Bluetooth logo while a Bluetooth MIDI device is connected, a bolt while charging, and the battery.
  On other pages the status bar also shows the preset name.
- **Preset name** in large letters. To its right, a **gear** that opens the Preset page.
- **Scene boxes** **1 2 3 4**, the current scene filled.
- **The chain**: one tile per block, in signal order, joined by arrows. Each tile shows the block's name and
  colour and, by default, its main setting (OD/FX type, amp model, IR, delay time, and so on; the EQ tile draws its
  curve). A block that is off is dimmed and shows **Off**.
- **Footswitch bar**: what each footswitch does now (for example the preset it will load), with the mode
  (**PRESETS**, **SCENES**, **STOMP**, or the looper state) in the middle. Messages appear here too.

## Moving around Home

Turn the edit knob to move through, in order: the preset name, the gear, the scene boxes, then the blocks. Press to
open what is selected:

| Selected | Press |
|---|---|
| Preset name | Opens the **Presets** list. |
| Gear | Opens the **Preset** page. |
| Scene boxes | Turn to switch scenes (they switch as you turn); press or HOME when done. |
| A block | Opens its page. |
| **+** | Adds a block (Free chain only). |

![A block selected on Home](images/home-block-selected.png) ![The preset name selected](images/home-name-selected.png)

## A block's page

The top card shows the block's name, its type, model or IR, and an **On** / **Off** pill. Press the knob on the card
to switch the block on or off. Below are its controls:

- A number row: press to edit, turn to change, press again when done. Fast turns move further (**Fast turning** in
  Settings).
- A list row (type, model, IR, preset): a press opens it as a list; turn and press to pick, HOME to cancel. Holding
  the knob on the row edits it in place instead. (**Knob and lists > List settings** swaps press and hold.)

![The OD/FX page](images/odfx-page.png) ![Editing the gain](images/odfx-editing.png)

HOME goes back to Home. Each type keeps its own settings: switching Mod from Chorus to Phaser and back returns your
Chorus settings. Type changes and block switching fade smoothly, without clicks. When you switch Delay or Reverb off,
the echoes and tail ring out.

## Fixed and Free chains

Each preset has its own chain, of one of two kinds:

- **Fixed**: the eight blocks, always all there, each on or off, plus the **Wah** first (see [Wah](blocks.md#wah)). You can
  change their order.
- **Free**: up to 12 blocks in any order, starting from an empty chain. One Gate, one Amp and one Cab; up to 3 OD/FX,
  3 EQ, 3 Mod and 3 Delay; up to 2 Reverb. With more than one of a kind, they are named **Delay 1**, **Delay 2**, and
  so on.

Change it on the Preset page (gear) with the **Chain** row:

- Fixed to Free keeps the blocks that were on, in their order (**Free chain: the blocks that were on**).
- Free to Fixed brings back all eight (the ones that were missing come back off) and removes the extra copies
  (**Fixed chain (copies removed)**).

The chain (which blocks, their order, Fixed or Free) belongs to the preset, not to a scene.

**Adding a block (Free chain).** An empty chain shows **+ Add a block**. Otherwise there is a small **+** before the
first tile (adds at the start) and one after the last tile (adds at the end). Select it, press, and pick a kind from
the list. The list shows what is already used, for example **Delay (2 of 3)** or **Amp (in the chain)**. The last kind is
the **Wah** (one per chain). A new block
comes in switched on.

![An empty Free chain](images/home-free-empty.png) ![Adding a block](images/add-block-list.png)

**Removing a block (Free chain).** The last row of its page is **Remove from chain**. **Clear the chain** on the
Preset page empties the whole chain.

**Moving a block (both kinds).** On Home, select the block and hold the edit knob (0.5 s by default). Turn to move it
along the chain, press to put it down. HOME puts it back where it was. **Knob and lists > Hold to move a block** sets
the hold time, or **Off**.

![Moving the Amp along the chain](images/home-moving.png)

**Copies.** In a Free chain an extra copy (for example **Delay 2**) works like the first one, with one difference:
it keeps only its current type's settings. When you change a copy's type, its controls start from that type's
defaults. A module button opens the first block of its kind in the chain; each further press opens the next one.

**Tiles.** The fewer the blocks, the bigger the tiles: up to 4 blocks in a 2 x 2 grid with two lines of detail, up to
6 in 3 x 2, up to 8 in 4 x 2, a Fixed chain with the Wah in 5 x 2, more in 4 x 3.

![A Free chain of six blocks](images/home-free-6.png) ![A Free chain of twelve, with copies](images/home-free-12.png)

 **Display > Chain tiles show** picks what a tile shows.

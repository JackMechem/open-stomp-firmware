# NAM / IR packs: Model and Variant (v37)

Packs of captures (one amp at several gain settings, one cab with several mics and positions) are imported in one go
and picked on the pedal as a **Model**, then a **Variant**.

## Names
A slot named `Model | Variant` (space, pipe, space) is a variant of Model; any other name is a model of its own,
and so is the USB upload. The slot header's name may now run into its 16 reserved bytes: 47 characters
(`nam2os.slot_image`, `slots.c`); older slots read as before. Nothing else changed: presets still store the slot
(`amp_model`, `cab_ir`), so every saved preset is unaffected, and USB `slots` lists the names whole.

## On the pedal
- Amp page: **Model** (each model once, in the order of its first slot), then **Variant** (only when the model has
  more than one), Input, Output. Cab page: **IR**, then **Variant**, Level.
- The lists are views of the slot (`main.c` "Model / Variant": `pk_groups`, `pk_rows_in`, `pk_rows_out`, every
  main-loop pass): turning Variant picks that slot; turning Model picks the new model's variant **of the same name**
  if it has one (the same mic on another cab), else the one in the same place.
- Lists no longer show slot numbers or empty slots.

## Import (`tools/oslink.py import PATH... [--dry-run]`)
- A `.zip` is a pack (its single top folder, if any, is dropped); a folder holding files is a pack (with any zips
  inside as packs of their own); a folder holding only folders / zips: each of those is a pack; a single file is a
  model of its own.
- With more than one file of a kind in a pack: `Model | Variant`, Model = the zip / folder name, Variant = the file
  name (sub-folders included) without the words every file starts or ends with, or that repeat the model's name;
  '_' becomes a space; duplicates get " 2", " 3". One file: its own name. NAMs and IRs are named apart.
- Example: `SVT 610 pack.zip` / `SVT610/svt610_sm57.lite.nam` ... -> `SVT610 | sm57`, `SVT610 | g10 md421`, ...
- Fills the next empty slots; says when a pack needs more free slots than there are (100 per kind since v38, 50 before); skips a name
  already saved. `--dry-run` shows the names first.
- Open Stomp Manager: the same rules (ported), with Model / Variant pickers.

## Tests
`tests/emu_flash.py`: a 46-character name saved and listed whole; with slots SVT | sm57, Plain, SVT | md421,
Ampeg | md421, Ampeg | sm57: models SVT, Plain, Ampeg in that order, the variant rows pick the slots, a model change
keeps "md421", else the same place.

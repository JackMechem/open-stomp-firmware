# The shared storage (build 196)

NAM models, IRs, fitted filters, installed effects and shells share the flash that had a fixed part for each. (Never released: build 194, effects and shells
only; 195, items kept to the older places' edges.) A real pedal with 62 effects held 550 KB in 2 MB, and was full. A NAM slot was 16 KB for about 8, an IR's 32 KB for at most 17.

`drivers/pool.c`: about 2,060 sectors of 4 KB (3,395 from build 200: below). An item is a 64-byte record and the file, from the start of any sector. There is no table to keep: the records
are the table, read once at the start (`pool_scan`) and after each change. An item is known by its kind and number (a slot, or an effect's or shell's own).

- **Nothing moves with the update.** Older firmware's effects and shells have the same record. Its NAM and IR slots have none: the place says which slot it
  is (`bare`, seq 0), and a filter is in the last sector of a NAM slot's place. Saved again, a slot gets a record and can be anywhere.
- **Anywhere**: an item starts at any sector and ends at any other, in five stretches (between them: presets, settings, the hidden list, the shells' settings).
- **Where**: the smallest gap that holds it, so large ones stay.
- **Making room** (`plan`): when no gap is large enough but there is room, the stretch of that length with the least in it is cleared: where each item in it goes
  is worked out first, then each is copied and the old one dropped. `room` counts that. In the test it was refused with 85 KB free on average: 99 % full.
- **Older firmware in between** doesn't see most of this and writes from the start of its places, so into the middle of items whose record it leaves alone.
  Every record has the CRC of its whole file (`whole`). At a scan the sectors where an older place starts inside an item are looked at: one that begins like
  another item, or erased, has the whole item checked (`spoilt`), and a damaged one isn't there any more.
- **Going back for good**: the Manager lays a backup out the older way (its `fw_layout.rs`). Checked by starting build 193 in the emulator on such data.
- **An install** writes the file, then the record, then drops the version before: it needs room for both. Two versions there (a power cut): the higher `seq`
  counts, the other goes at the next change (`tidy`).
- **A delete** zeroes the record's magic, then erases: an erase that is cut off could leave the record with a damaged file.

`firmware/harness/pool_check.c` runs the storage code as it is on a flash in memory: about 12,700 operations, 2,000 to 4,000 power cuts (also in operations that move
things), older firmware in between; its argument is the random order. 22 of them passed: 71,000 cuts. On the way it found: a sector remembered as an old
version's after it was free (erased later with an effect in it), a third copy that came back after a delete, and an effect's record cut off half-way that was
listed under a nonsense number.

**No limits** (build 199): the tables have a place for every sector, 2,063, so the space runs out first, whatever is stored. A slot's number can be up
to 4095, without 100 (the USB upload in presets). A record keeps its low 8 bits where they were and the rest above the kind, so builds 194 to 198 know
numbers up to 255 (they list only the first 100) and take the sectors of a higher one for free. What they write into one is found out like older
firmware's: any sector inside it that begins like an item has the whole item checked. Estimated from the emulator for a pedal with 2,063 models:
the scan 0.1 s, the list 0.1 s, `slots` 0.3 s, nothing noticeable in a pass of the main loop.

Presets and settings stay where they are.

## More room (build 200)

3,395 sectors (13.3 MB) instead of 2,063. The four new stretches are `0x190000..0x200000`, `0x688000..0x700000`, `0xA80000..0xE40000` (all SORAN's old data)
and `0xF74000..0x1000000` (blank, after the presets).

- **Why it is safe.** In the dumps of all three pedals those sectors are the same byte for byte, and the official update file, run through the update
  loader's model (`tools/nuxdfu.py` `simulate`), writes every one of the old data's sectors again, with exactly those bytes. So going back to stock restores them.
- **Left alone:** `0xE40000..0xEE0000` has the owner's own IRs from the stock firmware (45 of its 160 sectors differ between the pedals).
  `0x100000..0x180000` is kept for this firmware: its resource area has about 250 bytes left. `0x180000..0x190000` is update mode's spare copy.
- **Stretches of their own**, though three touch older ones: no item runs from one into the other, so builds 196 to 199 never see half of one. They don't
  see what is in the new ones at all, and leave it alone.
- **Used last:** a new item goes into the older stretches while one has a gap for it, so most things are where older firmware finds them.
- **Going back to 196 to 199:** the Manager moves what is in the new stretches into the room there is in the old ones, and says what doesn't fit.
- **RAM:** the tables grow by 64 KB. The shells' list doesn't (1,800): the smallest shell that draws anything takes two sectors.

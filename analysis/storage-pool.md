# The shared storage (build 196)

NAM models, IRs, fitted filters, installed effects and shells share the flash that had a fixed part for each. (Never released: build 194, effects and shells
only; 195, items kept to the older places' edges.) A real pedal with 62 effects held 550 KB in 2 MB, and was full. A NAM slot was 16 KB for about 8, an IR's 32 KB for at most 17.

`drivers/pool.c`: about 2,060 sectors of 4 KB. An item is a 64-byte record and the file, from the start of any sector. There is no table to keep: the records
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

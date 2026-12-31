# The shared storage (build 195)

NAM models, IRs, fitted filters, installed effects and shells share the flash that had a fixed part for each. (Build 194, never released: effects and shells
only.) A real pedal with 62 effects held 550 KB in 2 MB, and was full. A NAM slot was 16 KB for about 8, an IR's 32 KB for at most 17.

`drivers/pool.c`: about 2,060 sectors of 4 KB. An item is a 64-byte record and the file, from the start of any sector. There is no table to keep: the records
are the table, read once at the start (`pool_scan`) and after each change. An item is known by its kind and number (a slot, or an effect's or shell's own).

- **Nothing moves with the update.** Older firmware's effects and shells have the same record. Its NAM and IR slots have none: the place says which slot it
  is (`bare`, seq 0), and a filter is in the last sector of a NAM slot's place. Saved again, a slot gets a record and can be anywhere.
- **Boxes**: an item never crosses the edge of an old place (16, 32 or 128 KB). Older firmware writes from the start of a place, so it spoils the record of
  all it writes over: after going back and forth an item is whole or gone. The exception is a filter older firmware writes into a place's last sector: an
  item there is spoilt, its CRC says so, and it doesn't load.
- **Where**: the smallest gap that holds it, in its kind's own part, then in the others', last in the shells' from its end down. Shells only in theirs.
- **Making room** (`plan`): when no gap is large enough but there is room, the box with the most free space is emptied, item by item, into other gaps, on
  paper first; then each is copied and the old one dropped. `room` counts that. Shells aren't moved.
- **An install** writes the file, then the record, then drops the version before: it needs room for both. Two versions there (a power cut): the higher `seq`
  counts, the other goes at the next change (`tidy`).
- **A delete** zeroes the record's magic, then erases: an erase that is cut off could leave the record with a damaged file.

`firmware/harness/pool_check.c` runs the storage code as it is on a flash in memory: about 12,700 operations, 1,000 to 4,000 power cuts (also in operations that move
things), older firmware in between; its argument is the random order. 22 of them passed: 65,000 cuts. On the way it found: a sector remembered as an old
version's after it was free (erased later with an effect in it), a third copy that came back after a delete, and an effect's record cut off
half-way that was listed under a nonsense number.

Not done: more than 100 slots of a kind (the pedal's menus and the Manager count on 100). Presets and settings stay where they are.

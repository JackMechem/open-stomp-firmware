# The effects' and shells' shared storage (build 194)

Before: 63 places of 32 KB for effects and 11 of 128 KB for shells. A real pedal with 62 effects held 550 KB in 2 MB, and was full.

Now `drivers/pool.c`: flash 0x700000..0xA80000 in 896 sectors of 4 KB. An item is what it was, a 64-byte record and the file, from the
start of any sector. There is no table to keep: the records are the table.

- **Nothing moves with the update.** An item of older firmware starts at a sector too, so it is one of the pool as it is.
- **An item never crosses its old place's edge** (32 KB for an effect, 128 KB for a shell). Older firmware writes from the start of a place,
  so it erases the record of all it writes over: an item is whole or gone after going back and forth, never half another's.
- **Best fit**, effects in their old part first, then from the end of the shells' part down. Shells stay in theirs (an older firmware's effect
  could cut one in two in the other).
- **An install** writes the file, then the record, then drops the old version: it needs room for both. A power cut leaves the old or the new
  one. Two versions left there: the higher `seq` counts, the other goes at the next install or delete (`tidy`).
- **A delete** zeroes the record's magic, then erases: an erase that is cut off could leave the record with a damaged file.

Room: about 3.3 MB in all; more than 200 effects of the usual size (8.8 KB on average).

`firmware/harness/pool_check.c` runs the three files as they are on a flash in memory: about 11,000 operations, thousands of power cuts, older firmware in
between. Its argument is the random order (22 of them passed). It found two bugs on the way: a sector remembered as an old version's after it
was free, erased later with an effect in it; and a third copy of a shell that came back after a delete.

Not done: NAM and IR slots (their number is where they are: they need a table), and moving items together when the gaps get small.

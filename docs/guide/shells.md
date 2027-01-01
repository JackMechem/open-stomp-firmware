# Shells

A shell draws the pedal's screens. Sounds, presets and settings are the same with every shell. Choose one in
**Settings > Appearance > Shell**:

- **Original**: the interface this guide shows. It is always there and can't be deleted.
- **[Experimental](new-interface.md)**, by psicojimi: other screens, in five styles. It comes with the firmware.
- **The ones you installed**, as many as there is room for (before build 199: 10). Open Stomp Manager has two more from Open Stomp: **Big Stage** (large text for the
  stage) and **Dashboard** (blocks, levels and scenes at a glance).

The chosen shell's own settings are the rows below **Shell**. Each shell keeps its values, also while another one is
chosen. A new version of a shell keeps them too; deleting a shell deletes them.

Screens a shell doesn't have look as in the original interface. Settings always does, in the shell's colours.

## When a shell doesn't work

A shell can't touch the sound. If it fails, the original interface comes up with a message, and the sound goes on. The
shell starts again the next time you power the pedal on, or when you choose it again.

- After three failures it stays off until you choose it again. The same goes for a shell that was starting when the pedal
  lost power.
- **To get the original interface at power-on**: power the pedal on with **the edit knob held down**, and hold it until
  Home appears (about 2 seconds). It stays the original one until you choose a shell again. This works on all three
  pedals. (Both footswitches held is update mode, something else.)

## Install and delete

In Open Stomp Manager: the **Shells** page. It installs the shells it comes with, and shells from files (`.osshell`), over USB.
It also chooses, sets up and removes them.

**Experimental** can be removed too. It then is in no list on the pedal, also after an update or **Reset Settings**, until
you install it again on the same page. That needs no file: it is part of the firmware, so removing it frees no space.

To write a shell: [the shell SDK](https://open-stomp.dev/firmware/shell-sdk). Without the Manager, install one from a
copy of the firmware's source:

```sh
tools/oslink.py shell install night_drive.osshell
```

A shell made for an older or newer firmware, or for another pedal, is not in the list. Deleting the shell in use brings
the original interface back.

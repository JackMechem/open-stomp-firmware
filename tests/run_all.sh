#!/usr/bin/env bash
# Every check, in parallel, with a one-line summary each: the desktop DSP / tuner checks (firmware/harness) and the
# emulator suites (tests/emu_*.py) on a firmware build, the flash gate's negative tests, and the boot copy of a solo
# update made from that build.
#
#   cd firmware && nix develop -c ../tests/run_all.sh [OUT]     (OUT: the build directory, default build)
#
# The build itself is not made here (make OUT=... OUT/v7-ui.bin first). Logs: $LOGS (default a temp directory).
# emu_dsp (sample-exact ARM vs desktop, needs a WAV) and emu_lcd / emu_app / emu_selector (other apps) aren't in it.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-build}
ELF=$ROOT/firmware/$OUT/v7-ui.elf
BIN=$ROOT/firmware/$OUT/v7-ui.bin
LOGS=${LOGS:-$(mktemp -d)}
[ -f "$ELF" ] && [ -f "$BIN" ] || { echo "no $ELF / $BIN: build it first (make OUT=$OUT $OUT/v7-ui.bin)"; exit 2; }
cd "$ROOT"

# The NAM model emu_flash saves into slots: open-stomp-lib's test model (A2, a SlimmableContainer) at a pinned commit,
# downloaded once into the cache and checked. OS_TEST_NAM (a path) overrides it.
if [ -z "${OS_TEST_NAM:-}" ]; then
    NAM_REV=03e0775cc8381eba45eb4eed9c76dbeb69455b46
    NAM_SHA=2d2d744516dc0197737a2c5001010429692d4cb20d72b08264781de626fcf4ca
    OS_TEST_NAM=${XDG_CACHE_HOME:-$HOME/.cache}/open-stomp/A2-$NAM_REV.nam
    if ! echo "$NAM_SHA  $OS_TEST_NAM" | sha256sum -c --status 2>/dev/null; then
        echo "downloading the test NAM model (open-stomp-lib $NAM_REV)..."
        mkdir -p "$(dirname "$OS_TEST_NAM")"
        curl -fsSL --retry 5 --retry-all-errors -o "$OS_TEST_NAM.part" \
                "https://raw.githubusercontent.com/JackMechem/open-stomp-lib/$NAM_REV/tests/data/nam/A2.nam" &&
            echo "$NAM_SHA  $OS_TEST_NAM.part" | sha256sum -c --status && mv "$OS_TEST_NAM.part" "$OS_TEST_NAM" ||
            { echo "could not download the test NAM model: set OS_TEST_NAM to an A2 .nam file"; exit 2; }
    fi
fi
export OS_TEST_NAM

echo "building the desktop checks..."
make -s -C firmware/harness >"$LOGS/harness-build.log" 2>&1 || { cat "$LOGS/harness-build.log"; exit 2; }

declare -A CMD
for t in chain_check eq_check fx_check od_check ir_check tuner_check cab_check looper_check drums_check; do
    CMD[$t]="(cd firmware/harness && ./build/$t)"
done
for t in emu_flash emu_usb emu_usb_audio emu_overload emu_mpu emu_tuner; do
    CMD[$t]="python3 -I tests/$t.py $ELF"
done
CMD[test_gate]="python3 -I tools/mkupdate.py solo $BIN -o $LOGS/gate-solo.bin >/dev/null && python3 -I tests/test_gate.py $LOGS/gate-solo.bin"
CMD[emu_solo]="python3 -I tools/mkupdate.py solo $BIN -o $LOGS/solo.bin >/dev/null && python3 -I tests/emu_solo.py $LOGS/solo.bin $BIN"
TINY_BACKUP=$ROOT/backup/tinystomp/dump1.bin                  # (private, not in the repository: skipped without it)
CMD[flash_parity]="python3 -I tools/mkupdate.py solo $BIN -o $LOGS/parity-solo.bin >/dev/null && python3 -I tests/test_flash_parity.py $LOGS/parity-solo.bin"
if [ -f "$TINY_BACKUP" ]; then
    CMD[emu_solo_tiny]="python3 -I tools/mkupdate.py solo $BIN -o $LOGS/solo-tiny.bin >/dev/null && python3 -I tests/emu_solo.py $LOGS/solo-tiny.bin $BIN $TINY_BACKUP"
else                                                            # (a stand-in Tiny Stomp flash: nuxdfu.stand_in)
    CMD[emu_solo_tiny]="python3 -I tools/mkupdate.py solo $BIN -o $LOGS/solo-tiny.bin >/dev/null && EMU_MODEL=3 python3 -I tests/emu_solo.py $LOGS/solo-tiny.bin $BIN"
fi

ms() { echo $(( $(date +%s%N) / 1000000 )); }
T0=$(ms)
for t in "${!CMD[@]}"; do
    ( s=$(ms); bash -c "${CMD[$t]}" >"$LOGS/$t.log" 2>&1; echo $? >"$LOGS/$t.rc"; echo $(( $(ms) - s )) >"$LOGS/$t.time" ) &
done
wait

fails=0
for t in $(printf '%s\n' "${!CMD[@]}" | sort); do
    rc=$(cat "$LOGS/$t.rc"); n=$(grep -cE '^(PASS|ok)( |$)' "$LOGS/$t.log"); f=$(grep -cE '^(FAIL|BAD|bad) ' "$LOGS/$t.log")
    sk=$(grep -cE '^SKIP' "$LOGS/$t.log")
    if [ "$rc" != 0 ] || [ "$f" != 0 ]; then st=FAIL; fails=$((fails + 1)); else st=ok; fi
    d=$(cat "$LOGS/$t.time")
    printf '%-14s %-4s %4d.%d s  %3d passed  %s%s\n' "$t" "$st" $((d / 1000)) $((d % 1000 / 100)) "$n" \
        "$( [ "$sk" != 0 ] && echo "($sk skipped: private files missing) ")" \
        "$( [ $st = FAIL ] && { grep -E '^(FAIL|BAD|bad) ' "$LOGS/$t.log" | head -3; [ "$rc" != 0 ] && tail -2 "$LOGS/$t.log"; } | tr '\n' ' ' | cut -c1-200)"
done
d=$(( $(ms) - T0 )); printf 'total %d.%d s, logs in %s\n' $((d / 1000)) $((d % 1000 / 100)) "$LOGS"
[ $fails = 0 ] && echo "ALL PASS" || echo "$fails FAILED"
[ $fails = 0 ]

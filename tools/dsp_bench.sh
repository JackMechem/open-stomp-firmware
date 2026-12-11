#!/usr/bin/env bash
# Per-block DSP cost on the pedal (custom firmware, USB): builds a 12-block free chain on preset 3, switches one block
# (and each type) on at a time and reads USB `prof` (each instance's share of the worst block in ~1 s, % of a 32-sample
# block). CHANGES THE PEDAL: preset 3's chain and switches (unsaved; load a preset to undo). analysis/free-chain.md.
cd "$(dirname "$0")/.."
L(){ python3 -I tools/oslink.py send "$@" >/dev/null 2>&1; }
P(){ python3 -I tools/oslink.py send prof 2>/dev/null | grep "^prof" | tail -1; }
meas(){ # $1 inst name, rest: commands
  local inst=$1; shift
  for c in "$@"; do L "$c"; done
  sleep 1.2; L prof; sleep 1.0
  local r; r=$(P); local v; v=$(echo "$r" | tr ' ' '\n' | grep "^$inst=" | cut -d= -f2)
  local w; w=$(echo "$r" | grep -o "worst=[0-9.]*" | cut -d= -f2)
  echo "$inst ${*: -1} : ${v:-0} (worst $w)"
}
L "preset 3"; sleep 1
L "chain free"; L "chain drive,drive2,amp,cab,eq,eq2,mod,mod2,delay,delay2,rev,rev2"; python3 -I tools/oslink.py send chain | tail -1
for b in gate drive_on drive2 amp cab eq eq2 mod mod2 delay delay2 rev rev2; do L "$b 0"; done
sleep 1.5; L prof; sleep 1; echo "all off: $(P)"
meas amp "amp 1"; L "amp 0"
meas cab "cab 1"; L "cab 0"
L "drive_on 1"; for t in 0 1 2 3 4 5 6 7 8 9 10; do meas drive "od_type $t"; done; L "drive_on 0"
L "drive2 1"; for t in 0 3 9; do meas drive2 "drive2_type $t"; done; L "drive2 0"
L "eq 1"; for t in 0 1 2; do meas eq "eq_type $t"; done; L "eq 0"
L "eq2 1"; for t in 0 1 2; do meas eq2 "eq2_type $t"; done; L "eq2 0"
L "mod 1"; for t in 0 1 2 3 4 5 6 7 8; do meas mod "mod_type $t"; done; L "mod 0"
L "mod2 1"; for t in 0 6 8; do meas mod2 "mod2_type $t"; done; L "mod2 0"
L "delay 1"; for t in 0 1 2 3 4; do meas delay "delay_type $t"; done; L "delay 0"
L "delay2 1"; for t in 0 2 4; do meas delay2 "delay2_type $t"; done; L "delay2 0"
L "rev 1"; for t in 0 1 2 3 4; do meas rev "rev_type $t"; done; L "rev 0"
L "rev2 1"; for t in 0 1 2 3 4; do meas rev2 "rev2_type $t"; done; L "rev2 0"
L "chain gate,amp"; L "amp 0"; meas gate "gate 1"; L "gate 0"
echo "off again: $(sleep 1.5; L prof; sleep 1; P)"

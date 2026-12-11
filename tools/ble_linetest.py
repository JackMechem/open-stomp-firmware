# Bluetooth tunnel test (v50+): syncs (09/0A), asks the pedal (ble blast) for numbered lines, resends gaps.
# Usage, from the repo root, connected over Bluetooth:
#   python3 -I tools/ble_linetest.py <alsa port, e.g. 128:0> <B/s> <lines> [file to save the received text to]
import re, subprocess, sys, time
port, rate, nl = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
def frame(t, payload):
    return " ".join(f"{b:02X}" for b in bytes([0xF0, 0x7D, 0x4F, 0x53, t]) + payload + b"\xf7")
def pack7(d):
    o = bytearray()
    for i in range(0, len(d), 7):
        g = d[i:i + 7]; o.append(sum((b >> 7 & 1) << k for k, b in enumerate(g))); o += bytes(b & 127 for b in g)
    return bytes(o)
def send(hexs): subprocess.run(["aseqsend", "-p", port, hexs], check=False)
def fl(bs):
    a = b = 0
    for x in bs: a = (a + x) % 127; b = (b + a) % 127
    return a, b
subprocess.run(["python3", "-I", "tools/oslink.py", "send", f"ble rate {rate}"], capture_output=True)
dump = subprocess.Popen(["stdbuf", "-oL", "aseqdump", "-p", port], stdout=subprocess.PIPE, text=True, bufsize=1)
time.sleep(0.8)
send(frame(9, b""))                                       # v50b: sync: 0A <next seq>
exp, t0 = None, time.time()
while exp is None and time.time() < t0 + 8:
    line = dump.stdout.readline()
    if "System exclusive" in line:
        b = bytes(int(x, 16) for x in line.split("System exclusive")[1].split())
        if b[:5] == b"\xf0\x7d\x4f\x53\x0a": exp = b[5]
if exp is None: print("no 0A"); sys.exit(1)
send(frame(4, pack7(f"ble blast {nl}\n".encode())))
text, req, last_req, bad, dup, t0 = b"", 0, 0.0, 0, 0, time.time()
deadline = t0 + nl * 52 / rate + 12
while time.time() < deadline:
    line = dump.stdout.readline()
    if "System exclusive" not in line: continue
    b = bytes(int(x, 16) for x in line.split("System exclusive")[1].split())
    if b[:4] != b"\xf0\x7d\x4f\x53" or len(b) < 6: continue
    t = b[4]
    if t == 8: print("  08 lost, carry on from", b[5]); exp = b[5]; continue
    if t != 6: continue
    p = b[5:-1]
    if len(p) < 3 or fl(p[:-2]) != (p[-2], p[-1]): bad += 1; seq_ok = False
    else: seq_ok = True
    seq = p[0]
    if exp is None and seq_ok: exp = seq
    if seq_ok and seq == exp:
        text += p[1:-2]; exp = (exp + 1) & 127
        if b"ok ble blast" in text: break
        continue
    d = (seq - exp) & 127 if exp is not None else 0
    if seq_ok and d >= 64: dup += 1; continue                       # behind: a duplicate
    if time.time() - last_req > 0.3:
        send(frame(7, bytes([exp]))); req += 1; last_req = time.time()
dump.kill()
if len(sys.argv) > 4: open(sys.argv[4], "wb").write(text)
good = {int(m.group(1)) for m in re.finditer(rb"blast (\d{3})[a-z]{39}\r\n", text)}
print(f"rate {rate}: {len(good)}/{nl} whole in {time.time() - t0:.1f} s, resend requests {req}, bad sums {bad}, duplicates {dup}, "
      f"end {b'ok ble blast' in text}")

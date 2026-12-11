#!/usr/bin/env python3
"""Live view of the Open Stomp pedal's screen in a browser, with remote control and screenshots (firmware build 64 on).

    python3 -I tools/osscreen.py [--port 8765] [--shots DIR]

then open http://localhost:8765. Close the Open Stomp Manager first: only one program can use the pedal's USB
serial port at a time.

The pedal keeps its screen in a framebuffer; 'fbsum' returns a checksum for each 8-line band and 'fb <band> <count>'
the pixels of the bands asked for (firmware/apps/v7-ui/main.c), so only what changed crosses the cable. The page
shows it at twice the size. Keys and buttons send 'ui ...' commands, the same as the pedal's own controls.
"Save" writes the screen as a PNG and your note beside it into shots/ (default: the repository's shots/ folder).

No dependencies. Reconnects by itself when the pedal restarts.
"""
from __future__ import annotations

import argparse
import base64
import json
import os
import queue
import select
import struct
import sys
import termios
import threading
import time
import zlib
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

sys.path.insert(0, str(Path(__file__).resolve().parent))
from oslink import find_port  # noqa: E402

W, H, BAND = 320, 240, 8
NB = H // BAND
BAND_BYTES = W * BAND * 2
UI_KEYS = {"cw", "ccw", "press", "back", "hold", "sys", "savebtn", "geqbtn", "fsl", "fsr", "fsboth", "fshold"}


class Pedal(threading.Thread):
    """Owns the serial port: polls the screen, sends queued commands, reconnects."""

    def __init__(self):
        super().__init__(daemon=True)
        self.fd = None
        self.rx = b""
        self.frame = bytearray(W * H * 2)
        self.sums = [None] * NB
        self.seq = 0                       # +1 whenever the frame changes
        self.cond = threading.Condition()
        self.cmds: queue.Queue[str] = queue.Queue()
        self.state = "looking for the pedal"
        self.version = ""

    # -- serial --
    def _open(self):
        p = find_port()
        if not p:
            return False
        try:
            fd = os.open(p, os.O_RDWR | os.O_NOCTTY)
        except OSError as e:
            self.state = f"cannot open {p}: {e.strerror}"
            return False
        a = termios.tcgetattr(fd)
        a[0] = a[1] = a[3] = 0
        a[2] |= termios.CS8 | termios.CREAD | termios.CLOCAL
        a[6][termios.VMIN], a[6][termios.VTIME] = 0, 0
        termios.tcsetattr(fd, termios.TCSANOW, a)
        self.fd, self.rx = fd, b""
        self.sums = [None] * NB
        return True

    def _close(self, why):
        if self.fd is not None:
            try:
                os.close(self.fd)
            except OSError:
                pass
        self.fd = None
        self.state = why

    def _send(self, line: str):
        os.write(self.fd, (line + "\n").encode())

    def _reply(self, prefix: str, timeout=2.0) -> str | None:
        """The next line starting with `prefix` (status lines and others are skipped)."""
        end = time.monotonic() + timeout
        while True:
            while b"\n" in self.rx:
                line, self.rx = self.rx.split(b"\n", 1)
                s = line.decode(errors="replace").rstrip("\r")
                if s.startswith(prefix):
                    return s
            left = end - time.monotonic()
            if left <= 0:
                return None
            if select.select([self.fd], [], [], min(left, 0.2))[0]:
                chunk = os.read(self.fd, 1 << 16)
                if not chunk:
                    raise OSError("port closed")
                self.rx += chunk

    def _ask(self, cmd: str, prefix: str, timeout=2.0) -> str | None:
        self._send(cmd)
        return self._reply(prefix, timeout)

    # -- screen --
    def _poll(self):
        r = self._ask("fbsum", "fbsum")
        if r is None:
            raise OSError("no reply to fbsum")
        if r == "fbsum disabled":
            self.state = "Screen sharing is off on the pedal: turn on Settings › USB › Screen sharing"
            self.sums = [None] * NB
            time.sleep(1.0)
            return
        self.state = "connected"
        if r == "fbsum off":
            self.state = "connected, but the pedal draws without a framebuffer (Settings: screen memory)"
            return
        sums = r.split()[1:]
        if len(sums) != NB:
            raise OSError(f"unexpected fbsum reply: {r[:60]}")
        changed = [i for i in range(NB) if sums[i] != self.sums[i]]
        runs, i = [], 0
        while i < len(changed):                    # contiguous runs of changed bands
            j = i
            while j + 1 < len(changed) and changed[j + 1] == changed[j] + 1:
                j += 1
            runs.append((changed[i], changed[j] - changed[i] + 1))
            i = j + 1
        for b0, n in runs:
            r = self._ask(f"fb {b0} {n}", "fb ", timeout=5.0)
            if r is None or not r.startswith(f"fb {b0} {n} "):
                raise OSError(f"bad reply to fb {b0} {n}: {(r or '')[:60]}")
            data = base64.b64decode(r.split(" ", 3)[3])
            if len(data) != n * BAND_BYTES:
                raise OSError(f"fb {b0} {n}: {len(data)} bytes")
            self.frame[b0 * BAND_BYTES:(b0 + n) * BAND_BYTES] = data
        for i in changed:
            self.sums[i] = sums[i]
        if changed:
            with self.cond:
                self.seq += 1
                self.cond.notify_all()

    def run(self):
        while True:
            if self.fd is None:
                if not self._open():
                    time.sleep(1.0)
                    continue
                try:
                    v = self._ask("version", "ok version", timeout=3.0)
                    self.version = v[len("ok version "):] if v else ""
                    build = int(self.version.split()[2]) if len(self.version.split()) > 2 else 0
                    if build < 64:
                        self._close(f"the pedal runs {'build ' + str(build) if build else 'a build before 63'}: "
                                    "screen mirroring needs build 64 or later")
                        time.sleep(3.0)
                        continue
                    self.state = "connected"
                except OSError as e:
                    self._close(f"lost the pedal: {e}")
                    continue
            try:
                while not self.cmds.empty():
                    self._send(self.cmds.get_nowait())
                self._poll()
                time.sleep(0.05)
            except OSError as e:
                self._close(f"lost the pedal ({e}); looking again")
                time.sleep(1.0)


def png(rgb565: bytes) -> bytes:
    rows = bytearray()
    for y in range(H):
        rows.append(0)
        for (p,) in struct.iter_unpack("<H", rgb565[y * W * 2:(y + 1) * W * 2]):
            r, g, b = p >> 11, p >> 5 & 63, p & 31
            rows += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


PAGE = """<!doctype html><html><head><meta charset="utf-8"><title>Open Stomp screen</title><style>
body{background:#16181c;color:#ddd;font:14px system-ui,sans-serif;margin:20px;display:flex;gap:24px}
canvas{width:640px;height:480px;image-rendering:pixelated;border:1px solid #333;background:#000;cursor:ns-resize}
#side{width:300px} button{background:#2a2e35;color:#ddd;border:1px solid #444;border-radius:6px;padding:6px 10px;margin:2px;cursor:pointer}
button:hover{background:#353a43} textarea{width:100%;height:90px;background:#1e2126;color:#ddd;border:1px solid #444;border-radius:6px}
h3{margin:14px 0 6px;font-size:13px;color:#999;text-transform:uppercase;letter-spacing:.05em} #st{color:#9a9} .k{color:#888;font-size:12px}
#saved{color:#9c9;font-size:12px;margin-top:6px;word-break:break-all}
</style></head><body>
<div><canvas id="c" width="320" height="240"></canvas><div id="st">…</div></div>
<div id="side">
<h3>Knob</h3>
<button data-k="ccw">◀ turn</button><button data-k="cw">turn ▶</button><button data-k="press">press</button><button data-k="hold">hold</button>
<div class="k">← → turn · Enter press · H hold · or the mouse wheel on the screen</div>
<h3>Buttons</h3>
<button data-k="back">Back / Home</button><button data-k="sys">SYS</button><button data-k="savebtn">SAVE</button><button data-k="geqbtn">GEQ</button>
<div class="k">Backspace back</div>
<h3>Footswitches</h3>
<button data-k="fsl">Left</button><button data-k="fsr">Right</button><button data-k="fsboth">Both</button><button data-k="fshold">Hold</button>
<div class="k">[ left · ] right · \\ both</div>
<h3>Screenshot</h3>
<textarea id="note" placeholder="What's wrong or what you'd like changed (optional)"></textarea>
<button id="save">Save screenshot + note</button> <span class="k">Ctrl+S</span>
<div id="saved"></div>
</div>
<script>
const c=document.getElementById('c'),x=c.getContext('2d'),img=x.createImageData(320,240),st=document.getElementById('st');
let seq=-1;
async function loop(){
  for(;;){
    try{
      const r=await fetch('/frame?after='+seq);
      seq=+r.headers.get('X-Seq'); st.textContent=r.headers.get('X-State');
      const b=new DataView(await r.arrayBuffer());
      if(b.byteLength===320*240*2){
        for(let i=0,j=0;i<320*240;i++,j+=4){const p=b.getUint16(i*2,true);
          const R=p>>11,G=p>>5&63,B=p&31;img.data[j]=R<<3|R>>2;img.data[j+1]=G<<2|G>>4;img.data[j+2]=B<<3|B>>2;img.data[j+3]=255;}
        x.putImageData(img,0,0);
      }
    }catch(e){st.textContent='viewer not running';await new Promise(r=>setTimeout(r,1000));}
  }
}
const key=k=>fetch('/key?k='+k,{method:'POST'});
document.querySelectorAll('button[data-k]').forEach(b=>b.onclick=()=>key(b.dataset.k));
c.addEventListener('wheel',e=>{e.preventDefault();key(e.deltaY>0?'cw':'ccw');},{passive:false});
async function save(){
  const r=await fetch('/shot',{method:'POST',body:document.getElementById('note').value});
  document.getElementById('saved').textContent='saved '+await r.text(); document.getElementById('note').value='';
}
document.getElementById('save').onclick=save;
document.addEventListener('keydown',e=>{
  if((e.ctrlKey||e.metaKey)&&e.key==='s'){e.preventDefault();save();return;}
  if(e.target.tagName==='TEXTAREA')return;
  const m={ArrowRight:'cw',ArrowLeft:'ccw',ArrowDown:'cw',ArrowUp:'ccw',Enter:'press',h:'hold',Backspace:'back',
           '[':'fsl',']':'fsr','\\\\':'fsboth'}[e.key];
  if(m){e.preventDefault();key(m);}
});
loop();
</script></body></html>"""


def make_handler(pedal: Pedal, shots: Path):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def _send(self, code, body: bytes, ctype="text/plain; charset=utf-8", extra=None):
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            for k, v in (extra or {}).items():
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            u = urlparse(self.path)
            if u.path == "/":
                return self._send(200, PAGE.encode(), "text/html; charset=utf-8")
            if u.path == "/frame":
                after = int(parse_qs(u.query).get("after", ["-1"])[0])
                with pedal.cond:
                    pedal.cond.wait_for(lambda: pedal.seq != after, timeout=1.0)
                    body, seq = bytes(pedal.frame), pedal.seq
                state = pedal.state + (f" · Open Stomp {pedal.version}" if pedal.fd is not None and pedal.version else "")
                return self._send(200, body, "application/octet-stream", {"X-Seq": str(seq), "X-State": state})
            self._send(404, b"not found")

        def do_POST(self):
            u = urlparse(self.path)
            n = int(self.headers.get("Content-Length") or 0)
            body = self.rfile.read(n) if n else b""
            if u.path == "/key":
                k = parse_qs(u.query).get("k", [""])[0]
                if k not in UI_KEYS:
                    return self._send(400, b"unknown key")
                pedal.cmds.put(f"ui {k}")
                return self._send(200, b"ok")
            if u.path == "/shot":
                shots.mkdir(parents=True, exist_ok=True)
                stem = datetime.now().strftime("%Y%m%d-%H%M%S")
                with pedal.cond:
                    frame = bytes(pedal.frame)
                (shots / f"{stem}.png").write_bytes(png(frame))
                note = body.decode("utf-8", errors="replace").strip()
                (shots / f"{stem}.txt").write_text(f"{note}\n\nfirmware: {pedal.version or '?'}\n", encoding="utf-8")
                return self._send(200, str(shots / f"{stem}.png").encode())
            self._send(404, b"not found")
    return Handler


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--shots", default=str(Path(__file__).resolve().parent.parent / "shots"))
    a = ap.parse_args()
    pedal = Pedal()
    pedal.start()
    srv = ThreadingHTTPServer(("127.0.0.1", a.port), make_handler(pedal, Path(a.shots)))
    print(f"Open http://localhost:{a.port}  (screenshots go to {a.shots}; Ctrl+C to stop)")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()

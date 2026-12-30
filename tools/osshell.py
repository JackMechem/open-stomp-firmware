#!/usr/bin/env python3
"""osshell: write, see and check Open Stomp shells (firmware/sdk/shell) on a computer.

    osshell.py new "Night Drive" [--author NAME] [-o night_drive.h]    a new shell to start from
    osshell.py info SHELL.h                                    who it is, its settings, the screens it draws
    osshell.py preview SHELL.h [-o DIR] [--only NAME]          pictures (PNG) of every screen it draws, on every model, in dark
                                                               and light colours, with every setting; DIR/index.html shows
                                                               them all. Says where text is cut or runs into other text
    osshell.py build SHELL.h [-o SHELL.osshell]                the file the pedal loads, checked in the emulator: that it stays
                                                               in its memory, how long it takes, that it draws the same there

SHELL.h holds one shell (one OS_SHELL). Pictures go to SHELL-preview/ unless -o says otherwise. preview and info need a C++
compiler (g++ or clang++) and Python with numpy; build also needs the firmware's toolchain (nix develop in firmware/).
What to write: firmware/sdk/shell/README.md."""
import argparse, hashlib, html, json, os, re, struct, subprocess, sys, tempfile, zlib
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import osshell_pack as P  # noqa: E402

FW = P.FW
SDK = os.path.join(FW, "sdk", "shell")
CACHE = os.path.join(os.environ.get("XDG_CACHE_HOME", os.path.expanduser("~/.cache")), "osshell")
W, H, SHOT = 320, 240, 320 * 240 * 2
KINDS = {1: "Home", 2: "Chain", 3: "Page", 4: "EQ", 5: "Settings", 6: "Presets", 7: "Pick", 8: "Name", 9: "Tuner", 10: "Ask"}
MODELS = {1: "dual", 2: "lite", 3: "tiny"}
FONTS = ("font_small", "font_body", "font_title", "font_big", "font_huge", "font_note")          # (enum oss_font_id)
ID_RE = re.compile(r"[a-z0-9][a-z0-9._-]*\Z")
# the same arithmetic on every computer and on the pedal, so that a picture is the same on both
SAME = "-ffp-contract=off -fno-math-errno"


def die(msg):
    sys.exit(f"osshell: {msg}")


def sh(cmd, what):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stdout + r.stderr)
        die(f"{what} failed" + (f" (code {r.returncode})" if not r.stderr else ""))
    return r.stdout


def shell_file(path):
    if not os.path.exists(path):
        die(f"{path}: no such file")
    n = len(re.findall(r"^\s*OS_SHELL\(\s*\w+\s*\)", open(path).read(), re.M))
    if n != 1:
        die(f"{path}: needs exactly one OS_SHELL(Name) (found {n or 'none'})")
    return os.path.abspath(path)


def fonts_file():
    """the pedal's fonts as the shells get them (4-bit coverage, column by column): where each one's glyphs and pixels
    are, then those"""
    import fontpack
    src = os.path.join(FW, "drivers", "font_data.h")
    text = open(src).read()
    out = os.path.join(CACHE, f"fonts-{hashlib.sha1((text + 'v3').encode()).hexdigest()[:12]}.bin")
    if not os.path.exists(out):
        head, body, at = [], b"", 16 * 16                        # (OSS_FONTS; the rest aren't given)
        for i in range(16):
            if i >= len(FONTS):
                head.append((0, 0, 0, 0))
                continue
            glyphs, cols, metrics = fontpack.read_font(text, FONTS[i])
            height, base = (int(v) for v in metrics.split(","))
            g, px = b"", bytearray()
            for (_, w, h, x0, y0, adv), col in zip(glyphs, cols):
                g += struct.pack("<HBBbbBx", len(px), w, h, x0, y0, adv)
                col = col + [0] * (len(col) & 1)
                px += bytes(a | b << 4 for a, b in zip(col[::2], col[1::2]))
            px += bytes(-len(px) % 8)
            head.append((at + len(body), at + len(body) + len(g), len(px), height | base << 8))
            body += g + bytes(px)
        os.makedirs(CACHE, exist_ok=True)
        with tempfile.NamedTemporaryFile(dir=CACHE, delete=False) as f:
            f.write(b"".join(struct.pack("<4I", *h) for h in head) + body)
        os.replace(f.name, out)
    return out


def digest(*parts):
    h = hashlib.sha1()
    for p in parts:
        h.update(str(p).encode())
    for d in (SDK, os.path.join(SDK, "oss")):
        for f in sorted(os.listdir(d)):
            if f.endswith((".h", ".cpp", ".ld")):
                h.update(open(os.path.join(d, f), "rb").read())
    return h.hexdigest()[:16]


def host(path):
    """the shell and the samples as a program for this computer (sdk/shell/preview.cpp)"""
    cxx = os.environ.get("CXX", "g++")
    exe = os.path.join(CACHE, digest(open(path).read(), path, cxx), "preview")
    if not os.path.exists(exe):
        os.makedirs(os.path.dirname(exe), exist_ok=True)
        # the pedal's rules, as errors where a compiler can tell: no exceptions, no double
        sh([cxx, "-std=c++17", "-O2", *SAME.split(), "-fno-exceptions", "-fno-rtti", "-Wall", "-Wextra", "-I" + SDK, f'-DSHELL_PATH="{path}"',
            os.path.join(SDK, "preview.cpp"), "-o", exe + ".new"], f"compiling {os.path.basename(path)}")
        os.replace(exe + ".new", exe)
    return exe


def info(path):
    """who it is (a dict), checked against what the file can hold"""
    i = json.loads(sh([host(path), "info"], "info"))
    asc = lambda s, n: len(s) <= n and all(32 <= ord(c) < 127 for c in s)
    if not i["id"]:
        die('the shell has no id: give its Info one, e.g. .id("jane.night-drive")')
    if len(i["id"]) > 24 or not ID_RE.match(i["id"]):
        die(f"id '{i['id']}': [a-z0-9] then [a-z0-9._-] only, at most 24 characters")
    if not i["name"] or not asc(i["name"], 23):
        die(f"name '{i['name']}': 1 to 23 characters, plain ASCII")
    if not asc(i["author"], 15):
        die(f"author '{i['author']}': at most 15 characters, plain ASCII")
    if i["version"] < 1:
        die("version: 1 or more")
    if not i["screens"] & 0x3FE:
        die("it draws no screen: write at least one of home, chain, page, eq, rows, name, tuner (with exactly the parameters in "
            "oss/shell.h: a function with others isn't found)")
    if i["over"]:
        die(f"{12 + i['over']} settings: at most 12")
    keys = [s["key"] for s in i["settings"]]
    for s in i["settings"]:
        n = f"setting '{s['name']}'"
        if not s["name"] or not asc(s["name"], 19):
            die(f"{n}: its name: 1 to 19 characters, plain ASCII")
        if s["key"] == 0xFFFFFFFF:
            die(f"{n}: its key can't be 4294967295 (the pedal's own)")
        if keys.count(s["key"]) > 1:
            die(f"{n}: its key, {s['key']}, is another one's too")
        if any(not asc(l, 15) or not l for l in s["labels"]):
            die(f"{n}: a choice has at most 15 characters, plain ASCII")
        if not asc(s["unit"], 3):
            die(f"{n}: its unit has at most 3 characters")
        if not -32768 <= s["lo"] <= s["def"] <= s["hi"] <= 32767 or not 1 <= s["step"] <= 32767 or (s["type"] == 2 and s["lo"] == s["hi"]):
            die(f"{n}: its default is outside its range, or the range or step makes no sense")
    if sum(len(s["labels"]) for s in i["settings"]) > 64:
        die("the lists have more than 64 choices together")
    return i


def value(s, v):
    return s["labels"][v] if s["type"] == 0 else ("On" if v else "Off") if s["type"] == 1 else f"{v}{' ' if s['unit'] else ''}{s['unit']}"


def values(s):
    if s["type"] != 2:
        return list(range(s["lo"], s["hi"] + 1))
    return sorted({s["lo"], s["def"], s["hi"]})


FIRST = ("home", "home-long-names", "chain", "page-reverb", "eq", "settings", "presets", "name", "tuner")   # for every setting


def jobs(path, inf, small=False):
    """what is drawn: (set, title, sample, theme, model, stop, values)"""
    sm = json.loads(sh([host(path), "samples"], "samples"))
    names = [s["name"] for s in sm]
    default = [s["def"] for s in inf["settings"]] + [0] * (12 - len(inf["settings"]))
    out = []
    for m in (2, 3, 1):
        if not inf["models"] >> m & 1:
            continue
        for s in sm:
            if s["models"] >> m & 1 and not (small and m == 1 and s["kind"] != 1):
                out.append((MODELS[m], s["name"], s["name"], "midnight", m, -1, default))
    m = next(m for m in (2, 3, 1) if inf["models"] >> m & 1)
    for s in sm:
        if s["models"] >> m & 1:
            out.append(("light", s["name"], s["name"], "porcelain", m, -1, default))
    first = [n for n in FIRST if n in names] or names[:1]
    for n in first:
        out.append(("violet", n, n, "violet", m, -1, default))
    if "home" in names:
        for k in range(24):
            out.append(("knob", f"home-stop-{k}", "home", "midnight", m, k, default))
    for i, s in enumerate(inf["settings"]):
        for v in values(s):
            if v != s["def"]:
                for n in first:
                    out.append((f"setting-{i + 1}", f"{re.sub(r'[^a-z0-9]+', '-', (s['name'] + ' ' + value(s, v)).lower()).strip('-')}-{n}", n, "midnight", m, -1,
                                default[:i] + [v] + default[i + 1:]))
    return out


def draw(path, js, tmp):
    """the pictures (an array of h x w RGB565 each), the notes by picture, and what the pedal would have given the shell"""
    jf, of = os.path.join(tmp, "jobs"), os.path.join(tmp, "shots")
    open(jf, "w").write("".join(f"{j[2]} {j[3]} {j[4]} {j[5]} {' '.join(map(str, j[6]))}\n" for j in js))
    log = sh([host(path), "shots", fonts_file(), jf, of], "drawing the samples (the shell crashed?)")
    notes = {}
    for l in log.splitlines():
        t = l.split(" ", 2)
        if t[0] == "note":
            notes.setdefault(int(t[1]), []).append(t[2])
        elif t[0] == "shot" and t[2] != "1":
            die(f"{js[int(t[1])][2]}: it drew nothing")
    px = np.fromfile(of, "<u2").reshape(-1, H, W)
    raw = open(of + ".in", "rb").read()
    n = len(raw) // len(js)
    return px, notes, [raw[i * n:(i + 1) * n] for i in range(len(js))]


def steps(path, js, tmp):
    """painting only what changed gives the same pictures: the ones that don't, by index"""
    log = sh([host(path), "steps", fonts_file(), os.path.join(tmp, "jobs")], "drawing the samples one after the other")
    return [(int(t[1]), int(t[2]), int(t[3])) for t in (l.split() for l in log.splitlines()) if t[0] == "differs"]


def rgb(px):
    r, g, b = px >> 11, px >> 5 & 63, px & 31
    return np.stack([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2], -1).astype(np.uint8)


def png(path, im):
    h, w, _ = im.shape
    raw = np.concatenate([np.zeros((h, 1), np.uint8), im.reshape(h, w * 3)], 1).tobytes()
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                           chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def report(js, notes, bad, every=False):
    """the notes, each once; True: something is wrong, not only cut"""
    by = {}
    for i, l in notes.items():
        for n in l:
            by.setdefault(n, []).append(js[i][2])
    wrong = sorted((n, list(dict.fromkeys(w))) for n, w in by.items() if not n.startswith("cut"))
    cut = sorted(((n, list(dict.fromkeys(w))) for n, w in by.items() if n.startswith("cut")), key=lambda c: -len(c[1]))
    for mark, l, most in (("!", wrong, 40), (" ", cut, 1000 if every else 12)):
        for n, w in l[:most]:
            print(f"  {mark} {n} in {', '.join(w[:3])}{f' and {len(w) - 3} more' if len(w) > 3 else ''}")
        if len(l) > most:
            print(f"    and {len(l) - most} more")
    for i, px, told in bad:
        print(f"  ! {js[i][0]}/{js[i][1]} after {js[i - 1][0]}/{js[i - 1][1]}: painting only what changed is {px} pixels off"
              + (f", {told} not told to the pedal" if told else ""))
    if bad:
        print("    (a drawing function changes something in the shell, or draws from something else than the description and the settings)")
    return bool(wrong or bad)


# ------------------------------------------------------------------------------------------------ commands
def screens(mask, model=None):
    return ", ".join(v for k, v in KINDS.items() if mask >> k & 1) or "nothing"


def say_stops(inf):
    for s in inf["badstops"]:
        print(f"  careful: stop {s} on Home has a turn or press the pedal doesn't run yet, so the knob never gets there (osshell_abi.h, enum oss_action)")


def cmd_info(a):
    i = info(shell_file(a.shell))
    say_stops(i)
    print(f"{i['name']}, id {i['id']}, by {i['author'] or '?'}, version {i['version']}; for {', '.join(v for k, v in MODELS.items() if i['models'] >> k & 1)}")
    print(f"  draws: {screens(i['screens'])}")
    print(f"  the pedal draws: {screens(~i['screens'] & 0x7FE)}")
    for s in i["settings"]:
        r = " / ".join(s["labels"]) if s["type"] == 0 else "On / Off" if s["type"] == 1 else f"{value(s, s['lo'])} .. {value(s, s['hi'])}"
        print(f"  {s['name']:20s} {r} (default {value(s, s['def'])}; key {s['key']})")


def cmd_preview(a):
    path = shell_file(a.shell)
    inf = info(path)
    js = jobs(path, inf)
    if a.only:
        js = [j for j in js if a.only in j[1] or a.only == j[0]] or die(f"--only {a.only}: no such picture")
    out = a.output or os.path.splitext(path)[0] + "-preview"
    with tempfile.TemporaryDirectory() as t:
        px, notes, _ = draw(path, js, t)
        bad = steps(path, js, t)
    sets = {}
    for j, p in zip(js, px):
        os.makedirs(os.path.join(out, j[0]), exist_ok=True)
        if j[0] == "knob" and sets.get("knob") and np.array_equal(p, px[js.index(next(x for x in js if x[2] == "home"))]):
            continue                                       # (no such stop)
        f = f"{j[0]}/{j[1]}.png"
        png(os.path.join(out, f), rgb(p))
        sets.setdefault(j[0], []).append((j[1], f, p))
    title = html.escape(inf["name"])
    names = {"lite": "Dual Stomp Lite", "dual": "Dual Stomp", "tiny": "Tiny Stomp", "light": "Light Theme", "violet": "Another Theme", "knob": "The Knob on Home"}
    names.update({f"setting-{i + 1}": s["name"] for i, s in enumerate(inf["settings"])})
    with open(os.path.join(out, "index.html"), "w") as f:
        f.write(f"<!doctype html><meta charset=utf-8><title>{title}</title><style>body{{font:14px system-ui;background:#222;color:#ddd;margin:24px}}"
                "div{display:flex;flex-wrap:wrap;gap:14px}figure{margin:0}img{display:block;border-radius:4px}figcaption{padding:4px 0;color:#aaa}</style>"
                f"<h1>{title}</h1>")
        for s, l in sets.items():
            f.write(f"<h2>{html.escape(names[s])}</h2><div>" + "".join(f'<figure><img src="{u}" width=320 height=240 loading=lazy><figcaption>{n}</figcaption></figure>'
                                                                       for n, u, _ in l) + "</div>")
    for s, l in sets.items():                              # (one picture of each set, for a quick look)
        cols, gap = 4, 8
        sheet = np.full((((len(l) + cols - 1) // cols) * (H + gap) + gap, cols * (W + gap) + gap, 3), 90, np.uint8)
        for i, (_, _, p) in enumerate(l):
            y, x = gap + i // cols * (H + gap), gap + i % cols * (W + gap)
            sheet[y:y + H, x:x + W] = rgb(p)
        png(os.path.join(out, f"sheet-{s}.png"), sheet)
    say_stops(inf)
    print(f"{os.path.join(out, 'index.html')}: {sum(map(len, sets.values()))} pictures of {inf['name']} ({screens(inf['screens'])})")
    if report(js, notes, bad, True):
        sys.exit(1)


# ------------------------------------------------------------------------------------------------ the pedal's sandbox, emulated
CODE_AT, CODE_MAX, RAM_AT, RAM_MAX, CALL, DESC, STOP = 0x80080000, 0x20000, 0x800A0000, 0xA0000, 188, 4096, 0x30000000
OWN_MAX = 0x18000                                          # SHELL_OWN_MAX (drivers/shellstore.h)
LIMIT = 10_000_000                                         # microseconds a call may take here (a screen: a few ms)


class Bad(Exception):
    pass


class Pedal:
    """a shell's file placed as drivers/shell.c does, with only its own code and memory there"""

    def __init__(self, f, fonts):
        from osfx import arm_cpu
        from unicorn import UC_HOOK_BLOCK, UC_PROT_ALL, UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE
        h = struct.unpack_from(P.HDR, f)
        (_, _, _, _, _, code, data, bss, entry, nrel, self.stack, arena) = h[:12]
        nset, nlab = h[16], h[17]
        o = (192 + 48 * nset + 16 * nlab + 31) & ~31
        up = lambda v, a: (v + a - 1) & ~(a - 1)
        c, d = bytearray(f[o:o + code]), bytearray(f[o + code:o + code + data])
        self.call = RAM_AT + self.stack
        self.desc = up(self.call + CALL, 32)
        self.fb = self.desc + DESC
        data_at = self.fb + SHOT
        self.font = up(data_at + data + bss, 32)
        table, body, at = b"", b"", self.font + 16 * 12
        for i in range(16):
            g, px, n, hb = struct.unpack_from("<4I", fonts, 16 * i)
            table += struct.pack("<IIBBxx", at + len(body), at + len(body) + 760, hb & 255, hb >> 8) if n else bytes(12)
            body += fonts[g:g + 760] + fonts[px:px + n] if n else b""
        self.end = up(at + len(body), 32) + arena
        if code > CODE_MAX or self.end > RAM_AT + RAM_MAX:
            raise Bad(f"too big for the pedal: {code:,} of {CODE_MAX:,} bytes of code, {self.end - RAM_AT:,} of {RAM_MAX:,} of memory")
        for i in range(nrel):
            r = struct.unpack_from("<I", f, o + code + data + 4 * i)[0]
            b, k = (d if r >> 31 else c), r & 0x3FFFFFFF
            v = struct.unpack_from("<I", b, k)[0]
            struct.pack_into("<I", b, k, v - P.DATA_BASE + data_at if r >> 30 & 1 else v + CODE_AT)
        mu = self.mu = arm_cpu()
        mu.mem_map(CODE_AT, CODE_MAX, UC_PROT_READ | UC_PROT_EXEC)
        mu.mem_map(RAM_AT, RAM_MAX, UC_PROT_READ | UC_PROT_WRITE)
        mu.mem_map(STOP, 0x1000, UC_PROT_ALL)
        mu.mem_write(STOP, b"\x00\xbf" * 8)
        mu.mem_write(CODE_AT, bytes(c)); mu.mem_write(RAM_AT, b"\xEF\xBE\xAD\xDE" * (self.stack // 4))
        mu.mem_write(data_at, bytes(d)); mu.mem_write(self.font, table + body)
        self.entry, self.count, size = CODE_AT + entry, 0, {}

        def block(_, a, n, __):                            # (its instructions: 4-byte ones start with 11101, 11110 or 11111)
            k = size.get((a, n))
            if k is None:
                k, p = 0, a - CODE_AT
                while 0 <= p < a - CODE_AT + n and p < code:
                    p += 4 if c[p + 1] >> 3 >= 29 else 2
                    k += 1
                size[a, n] = k
            self.count += k
        self.hook, self.counting = lambda: mu.hook_add(UC_HOOK_BLOCK, block, begin=CODE_AT, end=CODE_AT + CODE_MAX), None

    def counts(self, on):                                  # (counting makes it several times slower)
        if on and not self.counting:
            self.counting = self.hook()
            self.mu.ctl_flush_tb()                         # (what ran before the hook isn't counted otherwise)
        elif not on and self.counting:
            self.mu.hook_del(self.counting)
            self.counting = None

    def run(self, op, given, full=0):
        from unicorn import UcError
        import unicorn.arm_const as A
        desc, theme, sets, model = given[:DESC], given[DESC:DESC + 24], given[DESC + 24:DESC + 72], given[DESC + 72:]
        mu = self.mu
        mu.mem_write(self.desc, desc)
        mu.mem_write(self.call, struct.pack("<IiII", op, 0, CALL, 0) + model + sets + theme +
                     struct.pack("<9I", self.desc, self.fb, 0, 0, self.font, full, 0, 0, 0) + bytes(CALL - 128))
        mu.reg_write(A.UC_ARM_REG_R0, self.call); mu.reg_write(A.UC_ARM_REG_SP, self.call); mu.reg_write(A.UC_ARM_REG_LR, STOP | 1)
        self.count = 0
        try:
            mu.emu_start(self.entry, STOP, timeout=LIMIT)     # (count= would go wrong in IT blocks)
        except UcError as ex:
            pc, sp = mu.reg_read(A.UC_ARM_REG_PC), mu.reg_read(A.UC_ARM_REG_SP)
            if sp < RAM_AT or sp > self.call:
                raise Bad("it ran out of stack (a big array or deep recursion?)")
            raise Bad(f"it was ended at code offset 0x{pc - CODE_AT:x}: {ex}: it touched something that isn't its own")
        if mu.reg_read(A.UC_ARM_REG_PC) != STOP:
            raise Bad("it takes too long (stuck in a loop?)")
        return struct.unpack("<i", mu.mem_read(self.call + 4, 4))[0], struct.unpack("<I", mu.mem_read(self.call + 116, 4))[0], self.count

    def shot(self):
        return np.frombuffer(bytes(self.mu.mem_read(self.fb, SHOT)), "<u2").reshape(H, W)

    def stack_used(self):
        s = np.frombuffer(bytes(self.mu.mem_read(RAM_AT, self.stack)), "<u4")
        t = np.nonzero(s != 0xDEADBEEF)[0]
        return self.stack - 4 * int(t[0]) if len(t) else 0


def where(elf, pc):
    """the source line of a code offset"""
    r = subprocess.run(["arm-none-eabi-addr2line", "-Cfe", elf, hex(pc)], capture_output=True, text=True).stdout.split("\n")
    return f"{r[0]}, {os.path.basename(r[1])}" if len(r) > 1 and "?" not in r[1] else "?"


def try_shell(f, js, given, px, elf, fast=False):
    """every sample in the emulated sandbox: what a whole picture costs by kind of screen, small changes, the stack"""
    fonts = open(fonts_file(), "rb").read()
    p = Pedal(f, fonts)
    cost, small = {}, {}

    def go(j, *a):
        try:
            return p.run(*a)
        except Bad as ex:
            m = re.search(r"code offset (0x[0-9a-f]+)", str(ex))
            raise Bad(f"{j[0]}/{j[1]}: {ex}" + (f" ({where(elf, int(m[1], 16))})" if m else ""))
    if go(js[0], 1, given[0])[0] != 1:
        raise Bad("it refused to start")
    for i, (j, g) in enumerate(zip(js, given)):
        p.counts(j[0] == js[0][0] and not fast)
        go(j, 2, g)
        if p.counting:
            p.counts(False); go(j, 3, g, 1); p.counts(True)    # (one that never ends: found quickly)
        r, bands, n = go(j, 3, g, 1)
        if r != 1:
            raise Bad(f"{j[0]}/{j[1]}: it says it draws this screen, but didn't")
        diff = int(np.count_nonzero(p.shot() != px[i]))
        if diff:
            raise Bad(f"{j[0]}/{j[1]}: {diff} pixels are not as on this computer (does it read memory it never set?)")
        k = g[2]
        if p.counting:
            cost[k] = max(cost.get(k, (0, "")), (n, j[1]))
        if fast and i >= 8:
            break
        if j[2] == "home" and j[0] == "lite" or not small and k == 1:
            t = bytearray(g)
            for what, at, v in (("nothing", 12, t[12]), ("the tempo", 12, t[12] ^ 1), ("a level meter", 512 + 112, 60)):
                t[at] = v
                small[what] = go(j, 3, bytes(t))[2]
    return cost, small, p


def build(path, inf, elf, stack):
    P.build(os.path.join(SDK, "entry.cpp"), elf, defs=[f'-DSHELL_PATH="{path}"'], opt="-O2 " + SAME)
    return P.pack(elf, inf["id"], inf["name"], inf["author"], stack, 0, inf["screens"], inf["models"], inf["version"], settings=inf["settings"])


def make(path, stack=0, every=True):
    """the file, checked: (bytes, info, cost by kind, small changes, the stack it used, the emulated pedal, the notes, what the pedal
    gave it for every picture, the pictures)"""
    inf = info(path)
    js = jobs(path, inf, small=True)
    with tempfile.TemporaryDirectory() as t:
        px, notes, given = draw(path, js, t)
        bad = steps(path, js, t)
        elf = os.path.join(t, "shell.elf")
        mk = lambda st: build(path, inf, elf, st)
        try:
            # first with plenty of stack, to see how much it takes; then with that and room for an interrupt's frame
            f = mk(16 * 1024)
            cost, small, p = try_shell(f, js, given, px, elf, not every)
            used = p.stack_used()
            f = mk(stack or max(1024, (used + 104 + 512 + 255) & ~255))
            _, _, p = try_shell(f, js, given, px, elf, True)
            own = sum(struct.unpack_from("<I", f, o)[0] for o in (20, 24, 36, 40))
            if own > OWN_MAX:
                raise Bad(f"it needs {own:,} bytes of memory of its own (variables and stack); there are {OWN_MAX:,}")
        except Bad as ex:
            die(f"the shell failed its check: {ex}")
    return f, inf, cost, small, used, p, (js, notes, bad), given, px


def cmd_build(a):
    path = shell_file(a.shell)
    f, inf, cost, small, used, p, notes, _, _ = make(path, a.stack)
    if len(f) > 0x20000 - 64:
        die(f"{len(f):,} bytes: the pedal's place for a shell holds {0x20000 - 64:,}")
    out = a.output or os.path.splitext(os.path.basename(path))[0] + ".osshell"
    open(out, "wb").write(f)
    h = struct.unpack_from(P.HDR, f)
    print(f"{out}: {inf['name']}, {len(f):,} bytes; id {inf['id']}, by {inf['author'] or '?'}, version {inf['version']}")
    print(f"  code {h[5]:,} of {CODE_MAX:,} bytes; memory {p.end - RAM_AT:,} of {RAM_MAX:,} (the pixels, the fonts; its own {h[6] + h[7]:,}); "
          f"stack {h[10]:,}, of which it used {used:,}")
    say_stops(inf)
    print(f"  draws: {screens(inf['screens'])}; the pedal draws: {screens(~inf['screens'] & 0x7FE)}")
    print("  a whole screen, at most (instructions; 600,000 are about 1 ms of the pedal's processor, which the sound shares):")
    for k, (n, name) in sorted(cost.items()):
        print(f"    {KINDS[k]:9s} {n:>10,}  {name}" + ("   slow: aim for under 1,500,000" if n > 1_500_000 else ""))
    if small:
        print("  Home when little changes: " + ", ".join(f"{k} {v:,}" for k, v in small.items()))
    print("  checked in the emulator: it stays in its memory and draws the same as on this computer")
    if report(*notes):
        print("  (see osshell.py preview)")


TEMPLATE = '''/* {name}: an Open Stomp shell (firmware/sdk/shell). See it:   tools/osshell.py preview {out}
 * Its id ({id}) is how the pedal keeps its settings: keep it once it is out. */
#pragma once
#include "oss/shell.h"

struct {ident} : oss::Shell<{ident}> {{
    static constexpr oss::Info info = oss::Info{{"{name}"}}.id("{id}").author("{author}");

    /* rows in Settings, under the shell's name; the number is the setting's key: never give it to another one */
    oss::List colours{{"Colours", 1, {{"Pedal", "Night"}}, 0}};
    oss::Switch chain_row{{"Show the Chain", 2, true}};

    void theme(oss::Theme &t)
    {{
        if (colours == 1) t = oss::make_theme(false, 0x05070D, 0x121826, 0x223050, 0x5CC8FF, 0xF0F4FA, 0x8C98AC, 0x465062, 0x0C111C);
    }}

    int at_preset = 0, at_scene = 0, at_chain = 0;          // the knob's stops on Home
    void layout(oss::Layout &l, const oss_home &h)
    {{
        l.stop(OSS_A_NEXT_STOP, OSS_A_MENU);
        at_preset = l.stop(OSS_A_NEXT_STOP, OSS_A_PRESETS);
        at_scene = h.flags & OSS_H_SCENES ? l.stop(OSS_A_SCENE, OSS_A_TURN) : -1;
        at_chain = chain_row ? l.stop(OSS_A_NEXT_STOP, OSS_A_CHAIN) : -1;
    }}

    void home(oss::Canvas &g, const oss_home &h)
    {{
        oss::Box all = oss::SCREEN.inset(8, 6);
        char v[8];

        oss::Box top = all.cut_top(20, 6);                  // the status line
        if (g.head.flags & OSS_F_MENU_ICON) g.menu_button(top.cut_left(26, 6));
        g.status(top, g.t.dim);

        if (h.flags & OSS_H_BAR) {{                          // the footswitches
            oss::Box bar = all.cut_bottom(36, 8);
            for (int i = 0; i < 2; i++) {{
                oss::Box b = bar.col(i, 2, 8);
                g.round(b, 8, g.t.panel);
                g.round({{b.x + 8, b.y + 8, 4, b.h - 16}}, 2, h.fs[i].led);
                g.fit({{b.x + 20, b.y, b.w - 28, b.h}}, h.fs[i].label, oss::Title, g.t.text);
            }}
        }}
        if (chain_row) {{                                    // the chain: an icon for each block
            oss::Box row = all.cut_bottom(28, 8);
            for (int i = 0; i < h.nblocks; i++) {{
                oss::Box b = row.col(i, h.nblocks > 8 ? h.nblocks : 8, 4);
                bool on = h.blocks[i].flags & OSS_B_ON;
                g.round(b, 6, on ? g.tint(h.blocks[i].color) : g.t.panel);
                g.icon(b.middle(18, 18), h.blocks[i].icon, on ? g.on_card(h.blocks[i].color) : g.t.off);
            }}
            if (h.stop == at_chain) g.round({{row.x, row.bottom() + 2, row.w, 3}}, 1, g.t.accent);
        }}
        if (h.flags & OSS_H_SCENES)                         // the scene
            g.text(all.cut_bottom(16, 6), h.scenes[h.scene & 3], oss::Body, h.stop == at_scene ? g.t.accent : g.t.dim, oss::Middle);

        if (h.preset) {{                                     // the preset
            g.number(v, h.preset);
            g.text(all.cut_top(24, 4), v, oss::Title, h.flags & OSS_H_EDITED ? g.t.warn : g.t.dim, oss::Middle);
        }}
        if (h.stop == at_preset) g.frame(all.inset(-2), 8, 2, g.t.accent, g.t.bg);
        g.fit(all.inset(4, 2), h.name, oss::Huge, g.t.text, oss::Middle, 2);
    }}
}};
OS_SHELL({ident})
'''


def cmd_new(a):
    ident = re.sub(r"\W", "", a.name.title().replace(" ", "")) or "MyShell"
    if ident[0].isdigit():
        ident = "Shell" + ident
    out = a.output or re.sub(r"\W+", "_", a.name.lower()).strip("_") + ".h"
    if os.path.exists(out):
        die(f"{out} exists")
    slug = lambda s: re.sub(r"[^a-z0-9]+", "-", s.lower()).strip("-") or "x"
    sid = (slug(a.author) + "." + slug(a.name))[:24].rstrip("-.")
    clean = lambda s, n: re.sub(r'[^ -~]|["\\]', "", s)[:n]
    open(out, "w").write(TEMPLATE.format(name=clean(a.name, 23), ident=ident, id=sid, author=clean(a.author, 15), out=out))
    print(f"{out}: {a.name}, a starting point (id {sid}); see it: tools/osshell.py preview {out}")


def main():
    p = argparse.ArgumentParser(prog="osshell.py", description=__doc__.split("\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                epilog=__doc__.split("\n", 2)[2])
    sub = p.add_subparsers(dest="cmd", required=True)
    q = sub.add_parser("new"); q.add_argument("name"); q.add_argument("--author", default="me", help="your name (the id starts with it)")
    q.add_argument("-o", "--output")
    q = sub.add_parser("info"); q.add_argument("shell")
    q = sub.add_parser("preview"); q.add_argument("shell"); q.add_argument("-o", "--output", metavar="DIR")
    q.add_argument("--only", metavar="NAME", help="only the pictures with this in their name, or this set (lite, tiny, light ...)")
    q = sub.add_parser("build"); q.add_argument("shell"); q.add_argument("-o", "--output")
    q.add_argument("--stack", type=int, default=0, help="bytes of stack (default: measured, with room to spare)")
    a = p.parse_args()
    {"new": cmd_new, "info": cmd_info, "preview": cmd_preview, "build": cmd_build}[a.cmd](a)


if __name__ == "__main__":
    main()

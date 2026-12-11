#!/usr/bin/env python3
"""Convert a NAM model's A2-Lite submodel into the Open Stomp firmware's weight format.

    nam2os.py MODEL.nam -o OUT_BASENAME [--name "Display Name"]

Writes:
  OUT.osnam     the blob the firmware engine loads (format below)
  OUT.h         the same blob as a C array, to embed in a firmware build
  OUT.lite.nam  the A2-Lite submodel as a plain WaveNet .nam, for the reference (open-stomp-lib)

Accepted (everything else is refused, so a model can't silently sound wrong):
  one layer array; input_size = condition_size = 1; channels = bottleneck = C (any C);
  per-layer kernel sizes and dilations; activation LeakyReLU (any slope) or ReLU;
  gating "none"; layer1x1 active; head1x1 inactive; no FiLM; groups 1;
  head conv C -> 1 with any kernel size and a bias; a head_scale.

Blob (little-endian):
  0   "OSNM"            magic
  4   u32 version = 1
  8   u32 C, u32 L (layers), u32 head_k, f32 head_scale, f32 sample_rate
  28  char name[32]
  60  L x {u32 kernel, u32 dilation, f32 slope}
  ..  f32 weights:
        rechannel w[C]
        per layer: conv w[k][o][i] (tap k-1 = current sample), conv bias[C], mixin w[C],
                   layer1x1 w[o][i], layer1x1 bias[C]
        head w[k][i] (tap head_k-1 = current), head bias
"""
import argparse
import json
import struct
import sys
from pathlib import Path


def pick_lite(o):
    """The A2-Lite submodel: the smallest WaveNet in a SlimmableContainer, or a plain WaveNet."""
    if o.get("architecture") == "WaveNet":
        return o
    if o.get("architecture") != "SlimmableContainer":
        sys.exit(f"unsupported architecture {o.get('architecture')!r}")
    subs = [s["model"] for s in o["config"]["submodels"] if s["model"].get("architecture") == "WaveNet"]
    if not subs:
        sys.exit("no WaveNet submodel")
    return min(subs, key=lambda m: len(m["weights"]))


def per_layer(v, n):
    return v if isinstance(v, list) else [v] * n


def convert(m):
    c = m["config"]
    if len(c["layers"]) != 1:
        sys.exit(f"{len(c['layers'])} layer arrays (A2-Lite has 1)")
    if c.get("head") not in (None, {}) or c.get("condition_dsp"):
        sys.exit("post-stack head / condition DSP not supported")
    la = c["layers"][0]
    C = la["channels"]
    checks = [
        (la["input_size"] == 1 and la["condition_size"] == 1, "input/condition size must be 1"),
        (la.get("bottleneck", C) == C, "bottleneck != channels"),
        ((la.get("layer1x1") or {}).get("active", True), "layer1x1 must be active"),
        (not (la.get("head1x1") or {}).get("active", False), "head1x1 not supported"),
        (la.get("groups_input", 1) == 1 and la.get("groups_input_mixin", 1) == 1, "groups != 1"),
        (all(not (la.get(k) or {}).get("active", False) for k in la if k.endswith("_film")), "FiLM not supported"),
    ]
    for ok, why in checks:
        if not ok:
            sys.exit(why)
    dil = la["dilations"]
    L = len(dil)
    ks = per_layer(la.get("kernel_sizes", la.get("kernel_size")), L)
    gm = per_layer(la.get("gating_mode", "gated" if la.get("gated") else "none"), L)
    if any(g != "none" for g in gm):
        sys.exit("gated layers not supported")
    slopes = []
    for a in per_layer(la["activation"], L):
        name = a if isinstance(a, str) else a.get("type")
        if name == "LeakyReLU":
            slopes.append(0.01 if isinstance(a, str) else a.get("negative_slope", 0.01))
        elif name == "ReLU":
            slopes.append(0.0)
        else:
            sys.exit(f"activation {name!r} not supported")
    head = la.get("head") or {"out_channels": la.get("head_size"), "kernel_size": 1, "bias": la.get("head_bias", False)}
    if head["out_channels"] != 1:
        sys.exit("head must have 1 output")
    hk = head.get("kernel_size", 1)
    if head.get("head_dilation", 1) != 1:
        sys.exit("head dilation not supported")
    hbias = head.get("bias", False)

    w = list(m["weights"])
    pos = 0

    def take(n):
        nonlocal pos
        if pos + n > len(w):
            sys.exit("weights too short for the config")
        s = w[pos:pos + n]
        pos += n
        return s

    def conv(cout, cin, k, bias):
        """NAM order: for out, for in, for tap; then bias. Returned as [tap][out][in]."""
        src = take(cout * cin * k)
        out = [0.0] * (k * cout * cin)
        it = iter(src)
        for o in range(cout):
            for i in range(cin):
                for t in range(k):
                    out[(t * cout + o) * cin + i] = next(it)
        return out, (take(cout) if bias else [0.0] * cout)

    blob_w = []
    rech, _ = conv(C, 1, 1, False)
    blob_w += rech
    for k in ks:
        cw, cb = conv(C, C, k, True)
        mw, _ = conv(C, 1, 1, False)
        lw, lb = conv(C, C, 1, True)
        blob_w += cw + cb + mw + lw + lb
    hw, hb = conv(1, C, hk, hbias)
    blob_w += hw + hb
    head_scale = take(1)[0]
    if pos != len(w):
        sys.exit(f"weights: used {pos} of {len(w)}")
    return C, L, ks, dil, slopes, hk, head_scale, blob_w


def build_blob(o, name=None, fallback_name="model"):
    """(blob, name, loudness, info) for a parsed .nam object."""
    m = pick_lite(o)
    C, L, ks, dil, slopes, hk, hs, wts = convert(m)
    sr = float(m.get("sample_rate") or o.get("sample_rate") or 48000.0)
    name = (name or (o.get("metadata") or {}).get("name") or fallback_name)[:31]
    blob = b"OSNM" + struct.pack("<4I2f", 1, C, L, hk, hs, sr) + name.encode()[:31].ljust(32, b"\0")
    for k, d, s in zip(ks, dil, slopes):
        blob += struct.pack("<2If", k, d, s)
    blob += struct.pack(f"<{len(wts)}f", *wts)
    loud = (o.get("metadata") or {}).get("loudness")
    rf = sum((k - 1) * d for k, d in zip(ks, dil)) + hk - 1
    return blob, name, (float(loud) if loud is not None else -18.0), dict(C=C, L=L, hk=hk, weights=len(wts), rf=rf, sr=sr, m=m)


SLOT_MAGIC, SLOT_KIND_NAM, SLOT_KIND_IR, SLOT_HDR = b"OSSB", 1, 2, 72


def slot_image(kind, payload, name, loudness=0.0):
    """Upload/storage unit shared by USB import and (later) flash slots:
    magic, u32 version 1, u32 kind, u32 payload_len, u32 payload_crc32, f32 loudness, char name[32],
    u32 reserved[4] (72 bytes), then the payload. Since v37 the name may run on into the reserved bytes: up to
    47 characters, NUL-terminated ("Model | Variant", tools/oslink.py import); firmware before v37 shows 31."""
    import zlib
    hdr = SLOT_MAGIC + struct.pack("<4If", 1, kind, len(payload), zlib.crc32(payload) & 0xFFFFFFFF, loudness)
    hdr += name.encode("ascii", "replace")[:47].ljust(48, b"\0")
    assert len(hdr) == SLOT_HDR
    return hdr + payload


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("model")
    ap.add_argument("-o", required=True)
    ap.add_argument("--name")
    a = ap.parse_args()
    o = json.loads(Path(a.model).read_text())
    blob, name, loud, info = build_blob(o, a.name, Path(a.model).stem)
    m, sr = info["m"], info["sr"]
    C, L, hk = info["C"], info["L"], info["hk"]
    out = Path(a.o)
    out.with_suffix(".osnam").write_bytes(blob)
    cname = "nam_" + "".join(ch if ch.isalnum() else "_" for ch in out.name).lower()
    words = struct.unpack(f"<{len(blob) // 4}I", blob)
    lines = [f"/* {name}: A2-Lite (C={C}, {L} layers), from {Path(a.model).name} by tools/nam2os.py */",
             "#pragma once", "#include <stdint.h>",
             f"static const uint32_t {cname}[{len(words)}] __attribute__((aligned(4))) = {{"]
    for i in range(0, len(words), 8):
        lines.append("    " + ", ".join(f"0x{x:08x}" for x in words[i:i + 8]) + ",")
    lines.append("};")
    lines.append(f"#define {cname.upper()}_LOUDNESS {loud:.3f}f  /* metadata loudness, dB */")
    out.with_suffix(".h").write_text("\n".join(lines) + "\n")
    lite = {"version": o.get("version", "0.7.0"), "architecture": "WaveNet", "config": m["config"],
            "weights": m["weights"], "sample_rate": sr, "metadata": o.get("metadata", {})}
    out.with_suffix(".lite.nam").write_text(json.dumps(lite))
    rf = info["rf"]
    print(f"{name}: C={C} layers={L} head_k={hk} weights={info['weights']} blob={len(blob)} B "
          f"receptive field {rf} samples ({rf / sr * 1000:.0f} ms) -> {out}.osnam/.h/.lite.nam")


if __name__ == "__main__":
    main()

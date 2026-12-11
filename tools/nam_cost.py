import json, sys
def lst(v, n): return v if isinstance(v, list) else [v] * n
def wavenet_cost(cfg):
    macs = act = layers = 0; chans = []
    for la in cfg["layers"]:
        C = la["channels"]; cin = la["input_size"]; dil = la["dilations"]; n = len(dil)
        ks = lst(la.get("kernel_sizes", la.get("kernel_size")), n)
        gm = lst(la.get("gating_mode", "gated" if la.get("gated") else "none"), n)
        bott = la.get("bottleneck", C)
        head = la.get("head_size") or (la.get("head") or {}).get("out_channels", 1)
        l1x1 = (la.get("layer1x1") or {"active": True}).get("active", True)
        macs += cin * C
        for d, k, g in zip(dil, ks, gm):
            co = 2 * bott if g in ("gated", "blended") else bott
            macs += k * C * co + cin * co + (bott * C if l1x1 else 0) + bott * head
            act += co; layers += 1
        hk = (la.get("head") or {}).get("kernel_size", 1)
        macs += C * head * hk
        chans.append(C)
    return macs, act, layers, chans
def models(o):
    a = o.get("architecture")
    if a == "WaveNet": yield "", o["config"]
    elif a == "SlimmableContainer":
        for i, s in enumerate(o["config"]["submodels"]):
            m = s["model"]
            yield f" [sub{i} max {s['max_value']}]", m["config"] if m["architecture"] == "WaveNet" else None
    else: yield f" ({a})", None
for f in sys.argv[1:]:
    o = json.load(open(f))
    for tag, cfg in models(o):
        name = (f.split("/")[-1][:40] + tag)
        if not cfg: print(f"{name:58s} unsupported"); continue
        m, a, L, ch = wavenet_cost(cfg)
        print(f"{name:58s} ch {str(ch):8s} L {L:2d} {m:6d} MAC/smp {a:4d} act  ~{m*48000*1.6/600e6*100:4.0f}% CPU")

"""Builds the "Kneecapped V2" preset pack from presets/base/Kneecapped V2 F.zaag.

- 12 keys: the F kick transposed to C..B (C-E below F, F#-B above). Every EQ band frequency and
  the static flanger delay move by the interval, so each one is the same kick at another pitch.
  Play the key's note: F is MIDI 53, so C = 48 ... B = 59.
- Variations of the F version (play F = MIDI 53).

Run:  python tools/make_kneecapped_pack.py
Writes presets/Kneecapped V2/NN Name.zaag (the number only sets the menu order).
"""
import os
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BASE = os.path.join(ROOT, "presets", "base", "Kneecapped V2 F.zaag")
OUT = os.path.join(ROOT, "presets", "Kneecapped V2")

KEYS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
F_INDEX = KEYS.index("F")
BANDS = {"pre": 4, "main": 8, "post": 5}

# modulation destination indices (Params.h getDests(): main, then pre, then post; freq/gain/q per band)
DEST_BASE = {"main": 0, "pre": 24, "post": 36}
def dest(eq, band, field):
    return DEST_BASE[eq] + (band - 1) * 3 + {"freq": 0, "gain": 1, "q": 2}[field]


def load():
    return ET.parse(BASE)


def params(tree):
    return {p.get("id"): p for p in tree.getroot().iter("PARAM")}


def get(tree, pid):
    return float(params(tree)[pid].get("value"))


def set_(tree, pid, value):
    ps = params(tree)
    if pid in ps:
        ps[pid].set("value", repr(float(value)))
    else:  # parameters added after the base preset was saved (e.g. key tracking)
        el = ET.SubElement(tree.getroot(), "PARAM", {"id": pid, "value": repr(float(value))})
        # keep PARAMs before SHAPES / MOTION
        root = tree.getroot()
        root.remove(el)
        idx = max(i for i, c in enumerate(root) if c.tag == "PARAM") + 1
        root.insert(idx, el)


def set_shape(tree, key, pts):
    shapes = tree.getroot().find("SHAPES")
    shapes.set(key, ";".join(f"{x:.5f},{y:.5f},{c:.4f}" for x, y, c in pts))


def add_route(tree, slot, env, dst, amt):
    set_(tree, f"mod{slot}_src", env)   # 1..4 = ENV 1..4
    set_(tree, f"mod{slot}_dst", dst)
    set_(tree, f"mod{slot}_amt", amt)


def save(tree, index, name):
    tree.getroot().set("presetName", name)
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, f"{index:02d} {name}.zaag")
    tree.write(path, encoding="UTF-8", xml_declaration=True)
    return path


def transpose(tree, semis):
    ratio = 2.0 ** (semis / 12.0)
    for eq, n in BANDS.items():
        for b in range(1, n + 1):
            pid = f"{eq}_b{b}_freq"
            set_(tree, pid, min(20000.0, max(20.0, get(tree, pid) * ratio)))
    set_(tree, "fx2_delay", min(20.0, max(0.05, get(tree, "fx2_delay") / ratio)))


def main():
    for f in os.listdir(OUT) if os.path.isdir(OUT) else []:
        if f.endswith(".zaag"):
            os.remove(os.path.join(OUT, f))

    written = []

    # --- 12 keys
    for i, key in enumerate(KEYS):
        t = load()
        transpose(t, i - F_INDEX)
        written.append(save(t, i + 1, f"Kneecapped V2 {key}"))

    n = len(KEYS)

    # --- Clipped: the internal clipper on, so it's ready to use without your own limiter
    t = load()
    set_(t, "clip_bypass", 0); set_(t, "clip_drive", 0.0); set_(t, "clip_tube", 0.15)
    set_(t, "clip_ceiling", -0.3); set_(t, "clip_stop", 1)
    written.append(save(t, n + 1, "Kneecapped V2 F Clipped"))

    # --- Dry: no space, no flanger (for layering / mono checks)
    t = load()
    set_(t, "sp_amount", 0.0); set_(t, "fx2_flanger", 0.0)
    written.append(save(t, n + 2, "Kneecapped V2 F Dry"))

    # --- Tail: longer release and a bigger side reverb
    t = load()
    set_(t, "release", 160.0); set_(t, "sp_amount", 0.45); set_(t, "sp_size", 0.72); set_(t, "sp_damp", 0.4)
    written.append(save(t, n + 3, "Kneecapped V2 F Tail"))

    # --- Punch: a fast pitch drop on the attack
    t = load()
    set_(t, "pitch_amt", 24.0); set_(t, "pitch_time", 28.0); set_(t, "pitch_curve", 0.75); set_(t, "phase_sync", 1)
    written.append(save(t, n + 4, "Kneecapped V2 F Punch"))

    # --- Screech: ENV 3 sweeps the 698 Hz peak up and down every 1/16, ENV 4 pumps the 4.2 kHz peak.
    # The moving peak eats some of the sub in the shaper, so the output is 2 dB up to match the others.
    t = load()
    set_(t, "fxenv3_len", 1); set_(t, "fxenv3_loop", 1)
    set_shape(t, "fx3", [(0.0, 0.0, 0.0), (0.5, 1.0, 0.0), (1.0, 0.0, 0.0)])
    add_route(t, 4, 3, dest("main", 6, "freq"), 0.09)
    set_(t, "fxenv4_len", 2); set_(t, "fxenv4_loop", 1)
    set_shape(t, "fx4", [(0.0, 1.0, 0.0), (0.5, 0.2, 0.0), (1.0, 1.0, 0.0)])
    add_route(t, 5, 4, dest("main", 7, "gain"), 0.2)
    set_(t, "out_gain", get(t, "out_gain") + 2.0)
    written.append(save(t, n + 5, "Kneecapped V2 F Screech"))

    # --- Any Key: every EQ band key-tracked around F, so one preset plays in tune on any note
    t = load()
    for eq, nb in BANDS.items():
        for b in range(1, nb + 1):
            set_(t, f"{eq}_b{b}_kt", 1.0)
    set_(t, "kt_ref", 53)
    set_(t, "fx2_flanger", 0.3)  # the static flanger can't follow the key, so less of it
    written.append(save(t, n + 6, "Kneecapped V2 Any Key"))

    for w in written:
        print(os.path.relpath(w, ROOT))


if __name__ == "__main__":
    main()

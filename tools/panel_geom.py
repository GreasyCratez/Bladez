"""panel_geom.py - where everything is on Bladez's eight pages, in screen pixels (1280 x 628).

One source for the print (panel_paint.py), the 3D bake (render_plates.py) and the live skin (make_skin.py).
Every row is a list of sections; a section is sliders and / or blocks of keys. Widths are counted in slider columns and
fitted to the row. The Q-Links follow from the same lists: every four neighbours of a row are a bank, so each control that
stands on a page has its own knob there (checked below).
"""
import math

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))
PANEL_Z = 0.42
CHEEK = 36
X0, X1 = 44, 1236
HEADER_Y = 32
ROW_A, ROW_B = 62, 342
TITLE_H, CAP_H, SLIDER_H, WIN_H = 22, 22, 190, 28       # section title, slider name, slider, value window
THUMB_W, THUMB_H = 60, 52                                # the cap's picture (cap + shadow)
CAP = (47, 34)                                           # the cap itself
BIG = 1.25                                               # the roomier pages: larger caps, wider columns
UNIT = 132.0                                             # widest column there
NEAR = 30.0                                              # between two sections that share a Q-Link bank; the rest of the room goes between banks
WIN_MOST = 92                                            # widest value window

WHITE, GREEN, RED, YELLOW, GREY, BLACK = "white", "green", "red", "yellow", "grey", "black"
CAPS = {WHITE: (226, 222, 208), GREEN: (92, 142, 98), RED: (178, 66, 48), YELLOW: (214, 168, 60), GREY: (134, 136, 132),
        BLACK: (34, 34, 33)}

# short name under the section title, cap colour. Colour = job: white time and speed, green cutoff and depth, red resonance,
# yellow envelope levels and touch, grey levels, black noise.
LAYER = {
    "feet": ("FEET", BLACK), "pspd": ("PW RATE", WHITE), "pwm": ("PWM", GREEN), "pw": ("WIDTH", GREEN), "noise": ("NOISE", BLACK),
    "hpf": ("CUTOFF", GREEN), "resh": ("RES", RED), "lpf": ("CUTOFF", GREEN), "resl": ("RES", RED), "il": ("INIT", YELLOW),
    "al": ("PEAK", YELLOW), "fa": ("ATTACK", WHITE), "fd": ("DECAY", WHITE), "fr": ("RELEASE", WHITE), "vcf": ("FILTER", GREY),
    "sine": ("SINE", GREY), "aa": ("ATTACK", WHITE), "ad": ("DECAY", WHITE), "as": ("SUSTAIN", YELLOW), "ar": ("RELEASE", WHITE),
    "lvl": ("LEVEL", GREY), "ib": ("BRIGHT", GREEN), "iv": ("LEVEL", GREY), "ab": ("BRIGHT", GREEN), "av": ("LEVEL", GREY),
}
SHARED = {
    "detune": ("DETUNE", BLACK), "mix": ("MIX I-II", GREY), "bril": ("BRIGHT", GREEN), "reso": ("RES", RED), "rmod": ("MIX", RED),
    "svco": ("PITCH", GREEN), "cdep": ("DEPTH", GREEN), "emix": ("MIX", GREY), "hmix": ("MIX", GREY), "htime": ("LENGTH", WHITE),
    "stime": ("TIME", WHITE), "gtime": ("TIME", WHITE), "drift": ("DRIFT", YELLOW), "volume": ("VOLUME", GREY),
    "sspd": ("SPEED", WHITE), "svcf": ("FILTER", GREEN), "svca": ("LEVEL", GREY), "tbend": ("BEND", BLACK), "tspd": ("SPEED", WHITE),
    "tvco": ("PITCH", GREEN), "tvcf": ("FILTER", GREEN), "ratk": ("ATTACK", WHITE), "rdec": ("DECAY", WHITE), "rdep": ("DEPTH", YELLOW),
    "rspd": ("SPEED", WHITE), "kbl": ("BRIGHT LOW", GREEN), "kbh": ("BRIGHT HIGH", GREEN), "kll": ("LEVEL LOW", GREY), "klh": ("LEVEL HIGH", GREY),
    "spread": ("SPREAD", GREY), "lpan": ("PAN I-II", GREY), "uni": ("UNISON", BLACK), "tune": ("TUNE", BLACK), "bend": ("WHEEL", BLACK),
    "rrange": ("RIBBON", BLACK), "cspd": ("SPEED", WHITE), "etime": ("TIME", WHITE), "efb": ("REPEAT", GREEN), "etone": ("TONE", GREEN),
    "htone": ("TONE", GREEN), "hpre": ("PRE", WHITE), "drive": ("DRIVE", RED), "width": ("WIDTH", GREY),
}
ON_PLAY = {"a_feet": "FEET I", "b_feet": "FEET II", "svco": "VIBRATO", "rmod": "RING", "cdep": "CHORUS", "emix": "ECHO", "hmix": "HALL", "stime": "SUSTAIN", "gtime": "GLIDE"}

# key colours (families of tones; muted on purpose)
CREAM, AMBER, SAGE, STEEL, BRICK, MUSTARD, DARK = ((206, 197, 172), (204, 132, 58), (126, 150, 116), (138, 152, 156), (166, 82, 60),
                                                  (200, 166, 74), (58, 57, 53))
FAMILY = {"Panel": DARK, "String": CREAM, "Brass": AMBER, "Flute": SAGE, "E": STEEL, "Clav": STEEL, "Harpsi": STEEL, "Organ": BRICK,
          "Guitar": SAGE, "Bass": BRICK, "Funky": MUSTARD}
SUBTITLE = {
    "PLAY": "two synths under every key", "LAYER I": "the first synth: oscillator, filters, tone", "I ENV": "the first synth: envelopes and touch",
    "LAYER II": "the second synth: oscillator, filters, tone", "II ENV": "the second synth: envelopes and touch",
    "MOD": "sub oscillator, ring modulator, touch", "KEYS": "how the keyboard, the voices and the wheels behave", "FX": "echo, hall, chorus, output",
}
HEAD = {"I ENV": "LAYER I", "II ENV": "LAYER II"}          # printed top right when it is not the tab's own name


def keys_of(pid, cols, units, names=None, most=84.0):
    """A block of keys for one choice (or one switch): it takes one Q-Link, like a slider."""
    p = panel.params[panel.ID[pid]]
    ks = [(pid, k, (names or {}).get(t, t)) for k, t in enumerate(p[7])] if p[6] == "choice" else [(pid, None, (names or {}).get(pid, p[1]))]
    return dict(pid=pid, keys=ks, cols=cols, units=units, most=most)


def acts(units, *ks):
    """One-shot keys (copy, swap). Touch only: a knob must not be able to overwrite a layer by accident."""
    return dict(pid=None, keys=[(pid, None, text) for pid, text in ks], cols=1, units=units, most=84.0)


def sound_rows(p, tones, copy):
    return [
        (ROW_A, [("OSCILLATOR", [p + x for x in ("feet", "pspd", "pwm", "pw")]), ("HIGH-PASS", [p + "hpf", p + "resh"]),
                 ("LOW-PASS", [p + "lpf", p + "resl"])]),
        (ROW_B, [("WAVES", [keys_of(p + "saw", 1, 1.0, {p + "saw": "Saw"}, 150), keys_of(p + "sq", 1, 1.0, {p + "sq": "Square"}, 150), p + "noise"]),
                 ("TONE", [keys_of(tones, 4, 4.2)]), ("LAYERS", [acts(1.2, copy, ("swap", "Swap"))])]),
    ]


def env_rows(p):
    return [
        (ROW_A, [("FILTER ENVELOPE", [p + x for x in ("il", "al", "fa", "fd", "fr")]), ("MIX", [p + x for x in ("vcf", "sine", "lvl")])]),
        (ROW_B, [("AMPLIFIER ENVELOPE", [p + x for x in ("aa", "ad", "as", "ar")]), ("INITIAL TOUCH", [p + "ib", p + "iv"]),
                 ("AFTER TOUCH", [p + "ab", p + "av"])]),
    ]


# page -> rows of (y, [(title, [slider id or block of keys, ...])]), left to right in Q-Link order
ROWS = {
    "PLAY": [(188, [("LAYERS", ["a_feet", "b_feet", "detune", "mix"]), ("OVERALL", ["bril", "reso", "rmod", "svco"]),
                    ("SPACE", ["cdep", "emix", "hmix", "htime"]), ("PLAYING", ["stime", "gtime", "drift", "volume"])])],
    "LAYER I": sound_rows("a_", "tone1", ("copy12", "Copy to II")),
    "I ENV": env_rows("a_"),
    "LAYER II": sound_rows("b_", "tone2", ("copy21", "Copy to I")),
    "II ENV": env_rows("b_"),
    "MOD": [(ROW_A, [("SUB OSCILLATOR", [keys_of("sfn", 2, 2.0), "sspd", "svco", "svcf", "svca"]), ("PRESSURE ADDS", ["tspd", "tvco", "tvcf"])]),
            (ROW_B, [("RING MODULATOR", ["ratk", "rdec", "rdep", "rspd", "rmod"]), ("TOUCH", ["tbend"]), ("VELOCITY", [keys_of("vel", 1, 1.3)]),
                     ("PRESSURE TO", [keys_of("pto", 1, 1.3)])])],
    "KEYS": [(ROW_A, [("KEYBOARD CONTROL", ["kbl", "kbh", "kll", "klh"]),
                      ("SUSTAIN", [keys_of("smode", 1, 1.0, {"Sustain I": "I", "Sustain II": "II"}), "stime"]),
                      ("GLIDE", [keys_of("gmode", 1, 1.0, {"Portamento": "Slide", "Glissando": "Steps"}), "gtime"])]),
             (ROW_B, [("VOICES", [keys_of("voices", 2, 2.0), "uni", "drift", "spread"]), ("BEND RANGE", ["bend", "rrange"]),
                      ("WHEEL TO", [keys_of("wheel", 1, 1.2)]), ("PEDAL TO", [keys_of("pedal", 1, 1.2)])])],
    "FX": [(ROW_A, [("TAPE ECHO", ["emix", "etime", "efb", "etone"]), ("HALL", ["hmix", "htime", "htone", "hpre"])]),
           (ROW_B, [("CHORUS", [keys_of("cmode", 1, 1.3), "cspd", "cdep"]), ("OUTPUT", ["width", "lpan", "drive", "tune", "volume"])])],
}
ON_PLAY_ONLY = {"tone1", "tone2"}            # on PLAY these are keys only; their Q-Links are on the layer pages
TOUCH_ONLY = {"copy12", "copy21", "swap", "ribbon"}


def banks(page):
    """The Q-Link banks: every four neighbours of a row, left to right. A row never shares a bank with the next one."""
    out = []
    for _, secs in ROWS[page]:
        ids = [q for q in ((i["pid"] if isinstance(i, dict) else i) for _, items in secs for i in items) if q]
        out += [ids[k:k + 4] for k in range(0, len(ids), 4)]
    assert len(out) <= 4, page
    return out


PAGES = [t[0] for t in panel.TABS]
QLINKS = {n: banks(n) for n in PAGES}
for _n in PAGES:
    _on = {i for _, _s in ROWS[_n] for _, _it in _s for _i in _it for i in ([k[0] for k in _i["keys"]] if isinstance(_i, dict) else [_i])}
    assert _on - TOUCH_ONLY == {i for _b in QLINKS[_n] for i in _b}, "a control without a Q-Link on " + _n

# ---- PLAY only ------------------------------------------------------------------------------------------------------------
TONE_Y = (64, 125)
TONE_H = 56
TONE_X, TONE_W = 80, (X1 - 80) / 12.0
LAMPS = [(1004 + 26 * k, HEADER_Y) for k in range(8)]
LAMP_R = 8
RIBBON = (204, 510, 1230, 602)                          # the felt strip
RIBBON_THUMB = 4                                        # invisible: the strip shows no cursor
RIBBON_TRAVEL = 2266                                    # touch travel in px; Bladez.cpp's kRibbonFull follows it
MPE_BUTTON = (52, 566)


def caption(pid, page):
    if page == "PLAY" and pid in ON_PLAY:
        return ON_PLAY[pid]
    return (LAYER[pid[2:]] if pid[:2] in ("a_", "b_") else SHARED[pid])[0]


def cap_of(pid):
    return (LAYER[pid[2:]] if pid[:2] in ("a_", "b_") else SHARED[pid])[1]


def tone_colour(name):
    return FAMILY[name.split()[0]]


def layout(page):
    """-> sections [(title, x0, x1, y)], sliders [(pid, x0, x1, y, big)], keys [(pid, option or None, text, colour, touch box)],
    cells {pid: the box its Q-Link frame must hold}"""
    sections, sliders, keys, cells = [], [], [], {}
    big = page != "PLAY"
    first = {b[0] for b in QLINKS[page]}
    for y, secs in ROWS[page]:
        width = lambda i: i["units"] if isinstance(i, dict) else 1.0
        name = lambda i: i["pid"] if isinstance(i, dict) else i
        units = sum(width(i) for _, items in secs for i in items)
        new_bank = lambda i: name(i) is None or name(i) in first
        near = NEAR * sum(not new_bank(items[0]) for _, items in secs[1:])
        wide = sum(new_bank(i) for _, items in secs for i in items) - 1
        room = X1 - X0 - near
        unit = min(UNIT if big else 74.5, (room - 14.0 * wide) / units)
        gap = (room - unit * units) / wide
        x = float(X0)
        for title, items in secs:
            if x > X0:
                x += gap if new_bank(items[0]) else NEAR
            start = x
            for n, i in enumerate(items):
                if n and name(i) in first:
                    x += gap
                x1 = x + unit * width(i)
                if not isinstance(i, dict):
                    s = (i, x, x1, y, big)
                    sliders.append(s)
                    cells[i] = slider_parts(s)["cell"]
                else:
                    c, r = i["cols"], math.ceil(len(i["keys"]) / i["cols"])
                    ky0, ky1 = y + TITLE_H + 8, y + 268
                    kw, kh = (x1 - x - 8) / c, min(i["most"], (ky1 - ky0) / r)
                    for k, (pid, opt, text) in enumerate(i["keys"]):
                        a, b = k % c, k // c
                        if pid in ("tone1", "tone2"):
                            col = tone_colour(text)
                        else:
                            col = DARK if pid in ("copy12", "copy21", "swap") else CREAM
                        kx = x + 4 + kw * a
                        keys.append((pid, opt, text, col, box(kx, ky0 + kh * b, kx + kw, ky0 + kh * (b + 1))))
                    if i["pid"]:
                        cells[i["pid"]] = box(x + 1, y + TITLE_H + 2, x1 - 1, y + 270)
                x = x1
            sections.append((title, start, x, y))
    if page == "PLAY":
        for s, pid in enumerate(("tone1", "tone2")):
            for k, t in enumerate(panel.params[panel.ID[pid]][7]):
                x = TONE_X + TONE_W * k
                keys.append((pid, k, t, tone_colour(t), box(x, TONE_Y[s], x + TONE_W, TONE_Y[s] + TONE_H)))
    return sections, sliders, keys, cells


def box(*v):
    return tuple(int(round(q)) for q in v)


def slider_parts(s):
    """The touch cell of one slider and what is in it (absolute pixels)."""
    _, x0, x1, y, big = s
    tw, th = thumb(big)
    cell = box(x0 + 1, y + TITLE_H + 2, x1 - 1, y + TITLE_H + 2 + CAP_H + SLIDER_H + WIN_H + 6)
    cx = (cell[0] + cell[2]) // 2
    top = cell[1] + CAP_H
    half = min(WIN_MOST, cell[2] - cell[0] - 4) / 2.0
    win = box(cx - half, cell[3] - WIN_H - 2, cx + half, cell[3] - 2)
    return dict(cell=cell, cx=cx, name=(cx, cell[1] + CAP_H // 2), track=(cx - tw // 2, top, tw, SLIDER_H), window=win,
                travel=(top + th / 2.0, top + SLIDER_H - th / 2.0), scale=BIG if big else 1.0)


def thumb(big):
    k = BIG if big else 1.0
    return int(THUMB_W * k), int(THUMB_H * k)


def key_face(b):
    return (b[0] + 2, b[1] + 2, b[2] - 3, b[3] - 3)

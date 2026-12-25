"""make_skin.py - Bladez's touch screen: live sliders, keys and lamps over the baked panels.

    python tools/make_skin.py build/params.json skins --preview docs/skin-preview

Eight pages of real sliders on six function keys. Touch a slider to move it (and to put its four on the Q-Links), double-tap for
the big knob overlay. A Q-Link bank is four neighbours of a row, left to right; a block of keys counts as one (the owner chose
sliders over the usual vertical knob columns for this plugin, and wants every control on a Q-Link of its own page).
"""
import argparse
import json
import os
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
from gen_ui import Obj, obj, entry, component_definition as comp, action, overlay_component, knob_overlay_data, button_data, dump_json  # noqa: E402
import gc_mark  # noqa: E402,F401  (the Greasy.wtf mark is stamped by panel_paint.py)
import panel  # noqa: E402
import panel_geom as G  # noqa: E402
from panel_paint import slug  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path)
ap.add_argument("out", type=Path)
ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview):
    path.mkdir(parents=True, exist_ok=True)
for old in list(args.out.glob("*")) + list(args.preview.glob("*.png")):
    if old.is_file():
        old.unlink()

P_ALL = json.loads(args.params.read_text(encoding="utf-8"))["params"]
assert len(P_ALL) >= len(panel.params) and all(p["name"] == q[1] for p, q in zip(P_ALL, panel.params)), "panel.py and build/params.json disagree"
P = P_ALL[:len(panel.params)]
ID = panel.ID
CHASSIS = here / "chassis"
FOCUS = "ffe0a048"
TEXT = (244, 236, 214)
VALUE_SIZE, VALUE_BIG = 25, 29                      # font height; about 18 and 21 px capitals
SHOW = {"lamp1": 1.0, "lamp2": 1.0, "lamp3": 1.0, "lamp4": 0.5, "tone1": 3 / 11.0, "tone2": 3 / 11.0}      # the preview's state


def handle(i):
    return "Parameter %d" % i


def rect(*v):
    return " ".join(str(int(round(x))) for x in v)


def norm(pid):
    return SHOW.get(pid, P[ID[pid]]["default"])


assets, defs, tabs, links, touch = {}, {}, [], [], []
defs["knob overlay"] = overlay_component("KnobOverlay", knob_overlay_data(False), "ff262824")
defs["bipolar overlay"] = overlay_component("KnobOverlay", knob_overlay_data(True), "ff262824")
for c in G.CAPS:
    for c in (c, c + "_big"):
        assets["cap_%s.png" % c] = Image.open(CHASSIS / ("cap_%s.png" % c)).convert("RGBA")


def value_label(size):
    return obj(("version", 1),
               ("textStyle", obj(("version", 1),
                                 ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(size)))),
                                 ("colour", "ff%02x%02x%02x" % TEXT), ("justification", "horizontallyCentred verticallyCentred"), ("case", "Original"))),
               ("type", "Value"), ("handleName", "Data"))


def slider_data(image, direction, handle_name):
    return obj(("version", 4), ("sliderType", "TrackAndThumb"), ("direction", direction), ("thumbImage", image), ("thumbTrackVisible", False),
               ("revealedImage", ""), ("revealType", "Normal"), ("handleName", handle_name))


def small(size):
    return ImageFont.truetype(str(here / "fonts" / "TitilliumWeb-Bold.ttf"), size)


def slider(s, page):
    pid = s[0]
    i = ID[pid]
    p = G.slider_parts(s)
    x0, y0, x1, y1 = p["cell"]
    w, h = x1 - x0, y1 - y0
    tx, ty, tw, th = p["track"]
    wx0, wy0, wx1, wy1 = p["window"]
    big = s[4]
    colour = G.cap_of(pid) + ("_big" if big else "")
    bip = panel.params[i][3] < 0
    key = "slider %s %d %d %d%s" % (colour, w, tx - x0, wx1 - wx0, " bi" if bip else "")
    if key not in defs:
        over = "bipolar overlay" if bip else "knob overlay"
        defs[key] = comp([action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", over),
                          action("Enter Pressed", "Show Overlay", "Data", over)],
                         [entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "10ffffff"), ("outlineColour", FOCUS), ("backgroundInset", 1.0),
                                                      ("outlineThickness", 2.0)), rect(0, 0, w, h), "No", "Show", "WhenFocussed"),
                          entry("slider", "Slider", slider_data("cap_%s.png" % colour, "Vertical", "Data"), rect(tx - x0, ty - y0, tw, th), "No", "Show", "Always"),
                          entry("value", "Label", value_label(VALUE_BIG if big else VALUE_SIZE), rect(wx0 - x0, wy0 - y0, wx1 - wx0, wy1 - wy0), "No", "Show", "Always")], "00000000")
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")), rect(x0, y0, w, h), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, w, h))
    fg.alpha_composite(assets["cap_%s.png" % colour], (tx, int(round(ty + (1 - norm(pid)) * (th - G.thumb(big)[1])))))
    unit = P[i].get("label") or ""
    s = P[i]["display"] + (" " + unit if unit else "")
    f = small(20 if big else 17)
    q = panel.params[i]
    texts = [s] + (list(q[7]) if q[6] == "choice" else ["%s%d %s" % ("-" if q[3] < 0 else "", abs(v), unit) for v in q[3:5]] if unit else ["-5.0 oct"])
    for t in texts:
        if ImageDraw.Draw(fg).textlength(t, font=f) > wx1 - wx0 - 2:
            wide.append((page, P[i]["name"], t))
    ImageDraw.Draw(fg).text(((wx0 + wx1) / 2.0, (wy0 + wy1) / 2.0), s, font=f, fill=TEXT, anchor="mm")


def key(k):
    pid, opt, text, _, b = k
    i = ID[pid]
    x0, y0, x1, y1 = b
    name = "key_%s_%s%s" % (slug(PAGE), pid, "" if opt is None else "_%d" % opt)
    assets[name + "_off.png"] = rest.crop(b)
    assets[name + "_on.png"] = lit.crop(b)
    n = len(panel.params[i][7]) if opt is not None else 1
    data = button_data(name + "_on.png", name + "_off.png", opt if opt is not None else 1, n)
    kids.append(entry(P[i]["name"] + ("" if opt is None else " " + text), "Button", data, rect(x0, y0, x1 - x0, y1 - y0), "No", "Show", "Always",
                      remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, x1 - x0, y1 - y0))
    on = (int(round(norm(pid) * (n - 1))) == opt) if opt is not None else norm(pid) > 0.5
    if on:
        fg.alpha_composite(assets[name + "_on.png"], (x0, y0))


def lamps():
    r = 13
    for k, (px, py) in enumerate(G.LAMPS):
        b = (px - r, py - r, px + r, py + r)
        a, z = rest.crop(b), lit.crop(b)
        strip = Image.new("RGBA", (2 * r, 6 * r))
        for n, im in enumerate((a, Image.blend(a, z, 0.42), z)):
            strip.paste(im, (0, 2 * r * n))
        name = "lamp_%d.png" % (k + 1)
        assets[name] = strip
        i = ID["lamp%d" % (k + 1)]
        kids.append(entry("circuit %d" % (k + 1), "Image", obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", name), ("numFrames", 3),
                                                               ("handleName", "Data")), rect(*b[:2], 2 * r, 2 * r), "No", "Show", "Always", remap=[("Data", handle(i))]))
        f = int(round(norm("lamp%d" % (k + 1)) * 2))
        fg.alpha_composite(strip.crop((0, 2 * r * f, 2 * r, 2 * r * (f + 1))), b[:2])


def ribbon():
    """A long slider that springs back: ResetOnGestureEnd returns the parameter to its default (0) when the finger lifts."""
    x0, y0, x1, y1 = G.RIBBON
    w, h = G.RIBBON_THUMB, y1 - y0
    glow = Image.new("RGBA", (w * 2, h * 2))
    d = ImageDraw.Draw(glow)
    d.ellipse((w - 22, 26, w + 22, 2 * h - 26), fill=(255, 176, 92, 120))
    glow = glow.filter(ImageFilter.GaussianBlur(13))
    d = ImageDraw.Draw(glow)
    d.rounded_rectangle((w - 4, 34, w + 4, 2 * h - 34), radius=4, fill=(255, 226, 176, 235))
    glow = glow.filter(ImageFilter.GaussianBlur(1.2)).resize((w, h), Image.LANCZOS)
    assets["ribbon_touch.png"] = glow
    i = ID["ribbon"]
    kids.append(entry("Ribbon", "Slider", slider_data("ribbon_touch.png", "Horizontal", "Data"), rect(x0, y0, x1 - x0, h), "No", "Show", "Always",
                      remap=[("Data", "ResetOnGestureEnd/" + handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, x1 - x0, h))
    fg.alpha_composite(glow, (int((x0 + x1 - w) / 2), y0))


def qmap(groups):
    m = {13 - 4 * g + k: ID[pid] for g, ids in enumerate(groups) for k, pid in enumerate(ids)}
    return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))


rest_wood = Image.open(CHASSIS / "plate_play_rest.png").convert("RGBA").crop((2, 60, 34, 412))
wide = []
for num, PAGE in enumerate(G.PAGES):
    rest = Image.open(CHASSIS / ("plate_%s_rest.png" % slug(PAGE))).convert("RGBA")
    lit = Image.open(CHASSIS / ("plate_%s_lit.png" % slug(PAGE))).convert("RGBA")
    assert rest.size == lit.size == (G.W, G.H)
    fg = Image.new("RGBA", rest.size)
    kids = []
    _, sliders, keys, cells = G.layout(PAGE)
    for s in sliders:
        slider(s, PAGE)
    for k in keys:
        key(k)
    if PAGE == "PLAY":
        lamps()
        ribbon()
    boxes = []
    for ids in G.QLINKS[PAGE]:
        if ids:
            q = [cells[pid] for pid in ids]
            assert len({c[1] for c in q}) == 1, "a bank sits in one row"
            boxes.append(rect(q[0][0] - 1, q[0][1] - 1, q[-1][2] - q[0][0] + 2, q[0][3] - q[0][1] + 2))
    assets["page_%d.png" % num] = rest.convert("RGB")
    _, fn, sub = panel.TABS[num]
    tabs.append(obj(("version", 1), ("tabName", PAGE), ("fnKeyIndex", fn), ("fnKeySubIndex", sub),
                    ("componentDefinition", comp([], kids, "ff3e403a", bg_image="page_%d.png" % num)), ("qlinkBoundsData", boxes)))
    links.append(obj(("Tab", fn + 1), ("SubTab", sub + 1), ("Bank Direction", "RowTopDown"), ("Q-Links", qmap(G.QLINKS[PAGE]))))
    im = rest.copy()
    im.alpha_composite(fg)
    name = "%d-%s" % (num + 1, PAGE.replace(" ", "_"))
    im.convert("RGB").save(args.preview / (name + ".png"))
    d = ImageDraw.Draw(im)
    for b in boxes:
        x, y, w, h = map(int, b.split())
        d.rounded_rectangle((x, y, x + w, y + h), 5, outline=(224, 160, 72), width=2)
    im.convert("RGB").save(args.preview / (name + " (Q-Link frames).png"))

for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]
        tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on page %d: %s / %s" % (ta + 1, na, nb))
assert not wide, "values too wide for their window: %s" % wide
placed = {n for _, n, *_ in touch}
missing = [p[1] for i, p in enumerate(panel.params) if not panel.LIVE_START <= i < panel.LIVE_START + panel.LIVE_COUNT and p[1] not in placed]
assert not missing, "not on any page: %s" % missing

total = 0
for name, im in assets.items():
    im.save(args.out / name, optimize=True)
    if not name.startswith("page_"):
        total += im.width * im.height * 4
print("skin: %d pictures, keys and caps unpack to %.1f MB (pages %.1f MB)" % (len(assets), total / 1e6, len(tabs) * G.W * G.H * 4 / 1e6))

# Tile art (3 x the tile): two rows of the coloured keys, cut from the baked plates, with the name's place left dark between
# them, and the wooden cheeks at the sides.
def key_blank(col, w, h, on):
    im = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(im)
    c = tuple(min(255, int(v * (1.18 if on else 0.94))) for v in col)
    d.rounded_rectangle((0, 0, w - 1, h - 1), 9, fill=tuple(int(v * 0.55) for v in c))
    d.rounded_rectangle((0, 0, w - 1, h - 8), 9, fill=tuple(min(255, int(v * 1.12)) for v in c))
    d.rounded_rectangle((3, 4, w - 4, h - 11), 7, fill=c)
    d.rounded_rectangle((w // 2 - 15, 12, w // 2 + 15, 20), 3, fill=(255, 236, 150) if on else (92, 30, 24))
    return im


art = Image.new("RGBA", (810, 330), (40, 41, 37, 255))
art.paste(rest_wood.resize((30, 330)), (0, 0))
art.paste(rest_wood.resize((30, 330)), (780, 0))
row = [G.DARK, G.CREAM, G.AMBER, G.SAGE, G.STEEL, G.BRICK, G.MUSTARD]
for y, order, on in ((12, (1, 2, 2, 3, 4, 5, 6), 1), (232, (6, 5, 4, 3, 1, 2, 2), 5)):
    for k, c in enumerate(order):
        art.alpha_composite(key_blank(row[c], 100, 86, k == on), (36 + 106 * k, y))
art.convert("RGB").save(args.params.parent / "tile_art.png")

strings = [obj(("key", handle(p["index"])), ("value", p["choices"])) for p in P if p["choices"] and panel.params[p["index"]][6] == "choice"]
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(("version", 1),
          ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs.items()]))),
          ("replacementStrings", strings), ("info", info), ("tabs", tabs))
q = obj(("version", 4), ("info", info), ("Screen Mode Q-Links", obj(("version", 4), ("map", links))), ("Program Mode Q-Links", qmap(G.QLINKS["PLAY"])))
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf-8")

"""panel_paint.py - the print on Bladez's panels and key caps, at 3x, for render_plates.py to project on the 3D model.

    python tools/panel_paint.py
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
PANEL = (66, 68, 62)            # dark grey-green
INK = (236, 229, 208)           # cream print
SOFT = (176, 172, 156)
RULE = (128, 128, 116)
OUT = os.path.join(HERE, "chassis")


def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf", "black": "TitilliumWeb-Black.ttf",
            "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(os.path.join(HERE, "fonts", name), int(round(size * S)))


def width(s, size, track=0.0, kind="semi"):
    f = font(size, kind)
    return sum(f.getlength(c) for c in s) / S + track * (len(s) - 1)


def text(d, x, y, s, size, fill=INK, anchor="lm", track=0.0, kind="semi", most=None):
    if most:                                       # never wider than its place
        while width(s, size, track, kind) > most and size > 12:
            size -= 0.5
            track = max(0.0, track - 0.2)
    f = font(size, kind)
    w = width(s, size, track, kind)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def base():
    rng = np.random.default_rng(77)
    h, w = G.H * S, G.W * S
    n = rng.normal(0, 1, (h // 2, w // 2)).astype(np.float32)
    n = np.asarray(Image.fromarray(np.clip(128 + n * 18, 0, 255).astype(np.uint8)).resize((w, h), Image.BILINEAR), np.float32) - 128
    a = np.array(PANEL, np.float32)[None, None, :] + (n * 0.10)[..., None]
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), "RGB")


def steps(pid):
    p = panel.params[panel.ID[pid]]
    return len(p[7]) if p[6] == "choice" else 11


def line(d, x0, y0, x1, y1, col, w):
    d.line([x0 * S, y0 * S, x1 * S, y1 * S], fill=col, width=max(1, int(round(w * S))))


def page(name):
    im = base()
    d = ImageDraw.Draw(im)
    gc_mark.stamp(im, 64 * S, int((G.HEADER_Y - 100 / gc_mark.ASPECT / 2) * S), 100 * S, INK)
    x = 182 + text(d, 182, G.HEADER_Y - 1, "BLADEZ", 31, INK, "lm", 5.0, "black") + 18
    line(d, x, G.HEADER_Y - 14, x, G.HEADER_Y + 14, SOFT, 1.4)
    text(d, x + 18, G.HEADER_Y, G.SUBTITLE[name], 22, SOFT, "lm", 0.3, "medium")
    if name == "PLAY":
        text(d, G.LAMPS[0][0] - 22, G.HEADER_Y, "CIRCUITS", 19, SOFT, "rm", 1.6)
    else:
        text(d, G.W - 74, G.HEADER_Y, G.HEAD.get(name, name), 22, INK, "rm", 3.0)
    sections, sliders, keys, _ = G.layout(name)
    for title, x0, x1, y in sections:
        cy = y + G.TITLE_H / 2.0
        w = text(d, x0 + 4, cy, title, 19, INK, "lm", 1.6, most=x1 - x0 - 6)
        if x0 + w + 16 < x1 - 6:
            line(d, x0 + w + 14, cy, x1 - 4, cy, RULE, 1.6)
            line(d, x1 - 4, cy, x1 - 4, cy + 7, RULE, 1.6)
    for s in sliders:
        p = G.slider_parts(s)
        text(d, p["name"][0], p["name"][1], G.caption(s[0], name), 23 if s[4] else 20, INK, "mm", 0.4, most=p["cell"][2] - p["cell"][0] - 4)
        n = steps(s[0])
        a, b = p["travel"]
        bip = panel.params[panel.ID[s[0]]][3] < 0
        for i in range(n):
            y = a + (b - a) * i / (n - 1)
            major = i in (0, n - 1) or n < 11 or i == 5
            for sgn in (-1, 1):
                k = p["scale"]
                line(d, p["cx"] + sgn * 24 * k, y, p["cx"] + sgn * (32 if major else 29) * k, y, INK if major else SOFT, 2.2 if bip and i == 5 else 1.5)
    if name == "PLAY":
        for k, t in enumerate(("I", "II")):
            text(d, 60, G.TONE_Y[k] + G.TONE_H / 2.0, t, 30, INK, "mm", 0, "bold")
        x0, y0, x1, y1 = G.RIBBON
        text(d, 48, y0 - 24, "RIBBON", 19, INK, "lm", 1.6)
        line(d, 48 + width("RIBBON", 19, 1.6) + 12, y0 - 24, G.X1 - 4, y0 - 24, RULE, 1.6)
        text(d, 52, y0 + 6, "where you", 20, SOFT, "lm", 0, "medium")
        text(d, 52, y0 + 28, "touch is zero", 20, SOFT, "lm", 0, "medium")
        c = (x0 + x1) / 2.0
        for i in range(-12, 13):
            xx = c + i * (x1 - x0 - G.RIBBON_THUMB) / 24.0
            line(d, xx, y0 - 13, xx, y0 - (5 if i % 12 else 3), INK if i % 12 == 0 else SOFT, 1.8 if i % 12 == 0 else 1.2)
    im.save(os.path.join(OUT, "print_%s.png" % slug(name)))
    # Key caps: one sheet the size of the page, each cap in its own colour with its name on it.
    sheet = Image.new("RGB", im.size, (90, 90, 86))
    d = ImageDraw.Draw(sheet)
    for pid, opt, label, col, b in keys:
        d.rectangle([v * S for v in b], fill=col)
        f = G.key_face(b)
        light = sum(col) > 300
        lamp = lamp_box(b)
        ty = (f[1] + f[3]) / 2.0 + 4.5
        if pid[2:] in ("saw", "sq"):                    # a tall switch with its wave drawn on it
            wave(d, (f[0] + f[2]) / 2.0, ty - 14, pid[2:], (22, 21, 19))
            ty += 34
        text(d, (f[0] + f[2]) / 2.0, ty, label, 22 if name == "PLAY" else 24, (22, 21, 19) if light else INK, "mm", 0.1, "semi", most=f[2] - f[0] - 8)
        d.rounded_rectangle([v * S for v in lamp], radius=2 * S, fill=(58, 20, 16))
    sheet.save(os.path.join(OUT, "keys_%s.png" % slug(name)))


def wave(d, cx, cy, kind, col):
    w, h = 27.0, 15.0
    pts = [(-1, 1), (0, -1), (0, 1), (1, -1), (1, 1)] if kind == "saw" else [(-1, 1), (-1, -1), (-0.33, -1), (-0.33, 1), (0.33, 1), (0.33, -1), (1, -1), (1, 1)]
    d.line([((cx + a * w) * S, (cy + b * h) * S) for a, b in pts], fill=col, width=int(3.4 * S), joint="curve")


def felt():
    """The ribbon: dark wine-red woven felt, worn a little paler along the middle where fingers run."""
    rng = np.random.default_rng(5)
    w, h = (G.RIBBON[2] - G.RIBBON[0]) * S, (G.RIBBON[3] - G.RIBBON[1]) * S
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    fibre = np.asarray(Image.fromarray(rng.integers(0, 255, (h, w // 6), dtype=np.uint8)).resize((w, h), Image.BICUBIC), np.float32) / 255.0 - 0.5
    fine = rng.random((h, w)).astype(np.float32) - 0.5
    rib = 0.5 + 0.5 * np.cos(yy * 2 * np.pi / 15.0)
    wear = np.exp(-((yy / h - 0.5) / 0.26) ** 2)
    lum = 0.74 + 0.16 * rib + 0.28 * fibre + 0.20 * fine + 0.22 * wear
    a = np.clip(lum[..., None] * np.array([92, 38, 31], np.float32), 0, 255).astype(np.uint8)
    Image.fromarray(a, "RGB").save(os.path.join(OUT, "felt.png"))


def lamp_box(b):
    f = G.key_face(b)
    c = (f[0] + f[2]) / 2.0
    return (c - 11, f[1] + 5, c + 11, f[1] + 10)


def slug(name):
    return name.lower().replace(" ", "_")


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    felt()
    for n in G.PAGES:
        page(n)
    print("print: %d pages" % len(G.PAGES))

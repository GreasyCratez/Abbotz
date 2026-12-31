#!/usr/bin/env python3
"""Abbotz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL  the box (eight knobs, a key above each, the dot display, the Macro, two footswitches) and its deck.
  MORE   the other controls.   KEYS  every switch.   MACRO  the depths and flip points.
  BENT   the circuit-bent board (tools/bent_board.py + tools/bent_spec.py).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir> [--page more|keys|macro]]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_filmstrip_data, knob_overlay_data, menu_overlay_data, overlay_component)  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402
import face3d as F  # noqa: E402
import params as T  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

CH = None
FONT_SEMI = F.SEMI
VALUE_COL = (244, 246, 250)
SS = 4
PARAMS = T.NAMES
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES, BOOLS = T.CHOICES, T.BOOLS
DEMO, DEMO_TEXT = dict(T.DEFAULTS), dict(T.TEXTS)
DEMO2 = dict({"Mix": .7, "Time": .4, "Feedback": .8, "Voice": 1.0, "Vowel": .75, "Macro": .6, "Engage": 0, "Macro Hold": 1, "Reverse": 1,
              "Mix Mode": 1, "Pre Half": 1, "Grains": 1, "Auto Vowel": 1, "Fluctuate": 1, "Freeze": 1, "Tails": 0, "Sync": 1,
              "M Feedback": .8, "M Voice": .2, "Flip Rev": .5, "Bend": 1})
DEMO2_TEXT = {"Mix": "In 70", "Time": "40 ms", "Feedback": "80 %", "Voice": "100 %", "Vowel": "O", "Macro": "60 %",
              "M Feedback": "+60", "M Voice": "-60", "Flip Rev": "at 50"}
PAGE_NAMES = ("more", "keys", "macro")


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(FONT_SEMI, size)


def vowel_film():
    """The 8 x 8 dots: our own mouth for the vowel, lit cool white in the holes of the face. Bound to the Vowel knob."""
    ext = 4 * F.DOT_P
    a, b = CH.at(F.DOTS[0] - ext, F.DOTS[1] - ext), CH.at(F.DOTS[0] + ext, F.DOTS[1] + ext)
    box = [int(round(a[0])), int(round(a[1])), int(round(b[0] - a[0])), int(round(b[1] - a[1]))]
    w, h = box[2:]
    frames, sc = 33, 4
    shapes = ((2.5, 3.5), (3.5, 2.5), (3.5, 1.5), (2.5, 2.5), (1.5, 1.5))       # half width, half height, in dots: A E I O U
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    for f in range(frames):
        x = 4 * f / (frames - 1)
        k = min(3, int(x))
        rx, ry = (shapes[k][j] + (shapes[k + 1][j] - shapes[k][j]) * (x - k) for j in (0, 1))
        im = Image.new("RGBA", (w * sc, h * sc), (214, 232, 255, 0))
        d = ImageDraw.Draw(im)
        for gy in range(8):
            for gx in range(8):
                e = math.hypot((gx - 3.5) / rx, (gy - 3.5) / ry)
                lit = min(1.0, max(0.0, 3.5 - 8 * abs(e - 1) * min(rx, ry)))
                if lit < .12:
                    continue
                q = CH.at(F.DOTS[0] + (gx - 3.5) * F.DOT_P, F.DOTS[1] + (gy - 3.5) * F.DOT_P)
                px, py = (q[0] - box[0]) * sc, (q[1] - box[1]) * sc
                r = F.DOT_R * (b[0] - a[0]) / (2 * ext) * sc
                for rr, c in ((r * .97, (176, 206, 244)), (r * .80, (212, 231, 255)), (r * .50, (240, 247, 255))):
                    d.ellipse([px - rr, py - rr, px + rr, py + rr], fill=tuple(int(14 + (v - 14) * lit) for v in c) + (255,))
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, f * h))
    return dict(kind="film", name="mouth", param="Vowel", box=box, strip="mouth.png", frames=frames, film=strip)


def knob(wg, p, x, y, label=None, page=False):
    kx, wx, ww = (F.PAGE_KX, F.PAGE_WX, F.PAGE_WIN_W) if page else (F.KX, F.WX, F.WIN_W)
    wg.append(dict(kind="knob", param=p, cx=x + kx, cy=y, wx=x + wx, wy=y + 15, size=F.DECK_KNOB, style="deck", ww=ww, wh=F.WIN_H,
                   label=label or p.lower(), label_at=(x + wx - ww / 2 + 1, y - 19)))


def key(wg, p, cx, cy, off, on, w=128, label=None, label_at=None, lit=F.COOL, sizes=(21,), pad_y=10):
    d = dict(kind="button", param=p, cx=cx, cy=cy, w=w, h=48, sizes=list(sizes), text=off, text_on=on, lit=lit, ink=F.PALE, ink_on=F.INK,
             off="key_%s_off.png" % p.lower().replace(" ", "_"), on="key_%s_on.png" % p.lower().replace(" ", "_"), pad=10, pad_y=pad_y, pure=1.0, glow=.55)
    if label:
        d.update(label=label, label_at=label_at)
    wg.append(d)


def face_widgets():
    wg = []
    for p, x, y in F.TOP:
        wg.append(dict(kind="knob", id="face " + p, param=p, cx=x, cy=y, wy=None, size=F.KNOB, style="case"))
    wg.append(dict(kind="knob", id="face Macro", param="Macro", cx=F.MACRO_AT[0], cy=F.MACRO_AT[1], wy=None, size=F.MACRO_D, style="macro"))
    for p, col in (("Engage", F.COOL), ("Macro Hold", F.COOL)):
        x, y = F.LEDS[p]
        wg.append(dict(kind="led", param=p, id="lamp " + p, cx=x, cy=y, r=F.DOT_R, flat=True, strip="led_%s.png" % p.lower().replace(" ", "_"), frames=2, glow_box=30,
                       colors=[col], off=(30, 30, 33)))
    for p, x in (("Engage", F.FOOT_X[0]), ("Macro Hold", F.FOOT_X[1])):
        wg.append(dict(kind="stomp", id="stomp " + p, param=p, cx=x, cy=F.FOOT_Y, size=F.FOOT_D, hw=dict(dome=True, lean=F.FOOT_LEAN, cap=(244, 237, 232), cap_metal=.22), touch=42, touch_at=(-4, 4)))
    for i, p in enumerate(F.UNDER):
        n = p.lower().replace(" ", "_")
        wg.append(dict(kind="button", id="face key " + p, param=p, cx=F.CELL_X[i % 4] + F.KEY_DX, cy=F.KEY_Y[i // 4], size=F.KEY_D, draw=lambda d, cx, cy, s, on: None,
                       lit=F.COOL, ring=0, color=(66, 66, 69), off="fkey_%s_off.png" % n, on="fkey_%s_on.png" % n, pad=25, pad_y=25, pure=1.0, glow=.6))

    for c, col in enumerate(T.PEDAL):
        for r, p in enumerate(col):
            x = F.COLS[c]
            if p == "Reverse":
                key(wg, p, x, F.ROWS[r] + 13, "OFF", "ON", w=172, label="reverse", label_at=(x - 84, F.ROWS[r] - 30))
            else:
                knob(wg, p, x, F.ROWS[r])
    return wg


def page_widgets(page):
    wg = []
    cols = F.PAGES[page]["cols"]
    for c, col in enumerate(dict(more=T.MORE, keys=T.KEYS, macro=T.MACRO)[page]):
        for r, p in enumerate(col):
            x, y = cols[c], F.PAGE_ROWS[r]
            if p in BOOLS or p in CHOICES:
                off, on = dict([("Mix Mode", ("NORMAL", "INPUT")), ("Sync", ("FREE", "SYNC"))]).get(p, ("OFF", "ON"))
                key(wg, p, x, y + 13, off, on, label=p.lower(), label_at=(x - 64, y - 25), pad_y=28)
            else:
                knob(wg, p, x, y, label=p[2:].lower() if p.startswith("M ") else None, page=True)
    for w in wg:
        w.setdefault("id", "%s %s" % (page, w["param"]))
    return wg


R = "%d %d %d %d"
BGC = "ff5e4330"                                       # the desk's brown, so a late picture never flashes grey


def film_image(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))


def page_children(face, extra):
    children = []
    for w in extra:
        if w["kind"] == "film":
            children.append(entry(w["name"], "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    order = {"led": 0, "knob": 1, "button": 3, "stomp": 4}
    for w in sorted(face, key=lambda w_: order[w_["kind"]]):
        remap = [("Data", H(w["param"]))]
        if w["kind"] == "legend":
            children.append(entry("%s %d" % (w.get("id", w["param"]), w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                                  R % (w["x"], w["y"], w["w"], w["h"]), "No", "Hide", "Always", remap=remap))
        elif w["kind"] == "lever":
            children.append(entry(w["param"] + " toggle", "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=remap))
        else:
            children.append(skin.entry_for(w, H, remap))
    return children


def rects_of(face, columns, chassis):
    parts = [w for w in face if w.get("label") or (w["kind"] == "knob" and w["style"] == "deck")
             or (w["kind"] == "button" and not str(w.get("id", "")).startswith("face"))]
    return [skin.qrect(parts, c, pad=2, ch=chassis) for c in columns]


def build_tui(face, extra, pages, chs, cell_defs):
    defs = list(cell_defs.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), BGC)))
    rects = rects_of(face, T.PEDAL, CH)
    prects = {p: rects_of(pages[p], getattr(T, p.upper()), chs[p]) for p in PAGE_NAMES}

    def tab(name, i, kids, bg, q):
        return obj(("version", 1), ("tabName", name), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                   ("componentDefinition", component_definition([], kids, BGC, bg_image=bg)), ("qlinkBoundsData", q))
    allkids = page_children(face, extra)
    tabs = [tab("PEDAL", 0, allkids, "bg_pedal.png", rects)]
    for i, p in enumerate(PAGE_NAMES):
        kids = page_children(pages[p], [])
        allkids = allkids + kids
        tabs.append(tab(p.upper(), i + 1, kids, "bg_%s.png" % p, prects[p]))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(tab("BENT", 4, bchildren, "bg_bent.png", brects))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    for what, got in (("definition", [k for k, _ in defs]), ("control", [dict(dict(c)["componentData"])["name"] for c in allkids + bchildren])):
        twice = sorted({n for n in got if got.count(n) > 1})
        if twice:
            sys.exit("make_skin: %s name used twice: %s" % (what, ", ".join(twice)))
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page)), rects, prects


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c)))
               for i, c in enumerate((T.PEDAL, T.MORE, T.KEYS, T.MACRO, bent_spec.qlink_columns(bent_spec.SPEC)))]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(T.PEDAL)))


def render_preview(bg, face, extra, assets, rects=(), demo=None, texts=None):
    norm = lambda p: float((demo or {}).get(p, DEMO.get(p, 0)))  # noqa: E731
    text = {**DEMO_TEXT, **(texts or {})}
    im = bg.convert("RGBA")
    for w in extra:
        if w["kind"] == "film":
            im.alpha_composite(stomp3d.frame(assets[w["strip"]], int(round(norm(w["param"]) * (w["frames"] - 1))), w["frames"]), tuple(w["box"][:2]))
    order = {"led": 0, "knob": 1, "button": 2, "stomp": 3}
    for w in sorted(face, key=lambda w_: order[w_["kind"]]):
        skin.preview(im, w, assets, norm, text.get(w["param"], ""), font(21), VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 120, 26, 255), width=3)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene")
    ap.add_argument("--page")
    a = ap.parse_args()
    if a.scene:
        widgets = page_widgets(a.page) if a.page else face_widgets()
        plain = [{k: v for k, v in w.items() if k != "draw"} for w in widgets]
        (F.build_page(plain, a.page, **F.PAGES[a.page]) if a.page else F.build(plain)).export(a.scene)
        return
    global CH
    CH = stomp3d.Chassis(os.path.join(HERE, "chassis"))
    chs = {p: stomp3d.Chassis(os.path.join(HERE, "chassis_" + p)) for p in PAGE_NAMES}
    face = skin.place(CH, face_widgets())
    pages = {p: skin.place(chs[p], page_widgets(p)) for p in PAGE_NAMES}
    extra = [vowel_film()]
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    pointers = {s: dict(ridge=True) for s in ("case", "macro", "deck")}
    skin.save_parts(CH, face, save, pointers, FONT_SEMI)
    # the other pages' parts get their own names
    for p in PAGE_NAMES:
        for w in pages[p]:
            if w["kind"] == "button":
                w["on"], w["off"] = p + "_" + w["on"], p + "_" + w["off"]
        skin.save_parts(chs[p], [w for w in pages[p] if w["kind"] != "knob"], save, pointers, FONT_SEMI)     # the knobs share the deck's strip
    for w in extra:
        save(w["strip"], w["film"])
    bg = CH.background()
    bg.convert("RGB").save(os.path.join(a.out, "bg_pedal.png"), optimize=True)
    bgs = {p: chs[p].background() for p in PAGE_NAMES}
    for p in PAGE_NAMES:
        bgs[p].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % p), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    cells = dict(skin.defs(face, VALUE_COL, height=25.0))
    for p in PAGE_NAMES:
        cells.update(skin.defs(pages[p], VALUE_COL, height=25.0))
    tui, rects, prects = build_tui(face, extra, pages, chs, cells)
    for name, data in (("TUI.json", tui), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        shots = [("PEDAL (clean)", render_preview(bg, face, extra, assets)), ("PEDAL (Q-Links)", render_preview(bg, face, extra, assets, rects)),
                 ("PEDAL (held, bypassed)", render_preview(bg, face, extra, assets, (), DEMO2, DEMO2_TEXT))]
        for p in PAGE_NAMES:
            shots += [(p.upper(), render_preview(bgs[p], pages[p], [], assets, (), DEMO2, DEMO2_TEXT)),
                      (p.upper() + " (Q-Links)", render_preview(bgs[p], pages[p], [], assets, prects[p]))]
        shots.append(("BENT", bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO)))
        for name, im in shots:
            im.convert("RGB").save(os.path.join(a.preview, "Abbotz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()

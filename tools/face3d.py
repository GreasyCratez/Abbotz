"""Abbotz's pages as stomp3d scenes, in flat page positions, measured off the owner's photo of the box it is a study of
(2026-12-30): a flat, square-edged pale box ruled edge to edge into cells by thin black lines; in each small cell a white knob
with a raised bar across it, a dark key in the top right corner and two lowercase lines at the bottom left; dots cut straight
into the face; one very large knob; a black name plate. Lettering, mark and the mouth on the dots are our own.
make_skin.py --scene exports them, tools/stomp3d/bake.py bakes tools/chassis*/. MIT, (c) 2026 GreasyCratez.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
from PIL import Image  # noqa: E402
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
GEO = os.path.join(HERE, "fonts", "Montserrat-SemiBold.ttf")

FACE, DECK_COL = (229, 226, 223), (229, 226, 223)
INK, RULE = (30, 30, 33), (52, 52, 55)
BLACK, PALE = (22, 22, 25), (246, 246, 246)
COOL = (206, 230, 255)                                  # every light on the box: the cool white of its dots

PEDAL = (14, 68, 642, 470)
VX = (127, 240, 352, 465)                               # the upright rules; the last runs the full height
HY1, HY2, SPLIT = 219, 367, 258
CELL_X = (14, 127, 240, 352)
ROW1, ROW2 = 144, 293
TOP = tuple((n, CELL_X[i % 4] + 48, ROW1 if i < 4 else ROW2) for i, n in enumerate(("Mix", "Balance", "Time", "Feedback", "Voice", "Vowel", "Mod", "Grind")))
# the key in each cell's corner, and what the key is called
UNDER = ("Mix Mode", "Pre Half", "Reverse", "Grains", "Freeze", "Auto Vowel", "Fluctuate", "Tails")
SECOND = ("input", "half pre", "reverse", "grains", "freeze", "auto", "fluctuate", "tails")
KNOB, KEY_D, KEY_DX, KEY_Y = 60, 25, 89, (92, 242)
MACRO_AT, MACRO_D = (561, 372), 146
FOOT_X, FOOT_Y, FOOT_D, FOOT_LEAN = (76, 302), 478, 58, (-17, -17)      # lean: the plungers tip left and towards the player
LEDS = {"Engage": (217, 390), "Macro Hold": (442, 390)}
DOTS, DOT_P, DOT_R = (560.5, 163), 20.8, 7.7            # centre of the 8 x 8 field, pitch, radius

DECK = (672, 14, 592, 600)
COLS = (770.5, 968, 1165.5)
RULES = (869, 1067)
ROWS = (146, 278, 410, 542)
HEAD_Y, HEAD_DX = 47, 77
DECK_KNOB = 72
KX, WX, WIN_W, WIN_H = -48, 41, 90, 34                  # a deck cell: knob left, name over its window right
PAGE_KX, PAGE_WX, PAGE_WIN_W = -58, 48, 120
PAGE_COLS, PAGE_RULES = (262, 640, 1018), (451, 829)
MACRO_COLS, MACRO_RULES = (190, 490, 790, 1090), (340, 640, 940)
PAGE_ROWS = (215, 321, 427, 533)


def styles():
    white = dict(shape="ridge", skirt=(238, 236, 233), cap_color=(240, 238, 235), rough=.44, coat=.12)
    # the bar across each knob, off the photo: tall at the pointing end, a ramp down to the tail (small knobs: down to nothing)
    small = dict(h=.105, w=.120, top=.098, tail=.82, end=0.0)
    return {"case": dict(white, height=.34, ridge=small), "deck": dict(white, height=.28, ridge=small),
            "macro": dict(white, height=.38, ridge=dict(h=.135, w=.098, top=.084, tail=1.0, end=.25, bevel=.010))}


def _scene(slabs, **kw):
    # dist: a long lens, so the boxes stand as square on the page as in the photo
    return stomp3d.Scene(slabs=slabs, styles=styles(), camera=dict(zoom=.985, sy=-.010, tilt=8.5, dist=110.0), key=.77, **kw)


def _slab(name, rect, color, height, radius, **kw):
    return dict(id=name, rect=list(rect), height=height, radius=radius, color=color, finish="powder", bevel=.018, **kw)


def _hw(sc, widgets):
    skin.scene(sc, widgets, SEMI, window=BLACK, rim=(40, 40, 43), key=(40, 40, 44))


def _rule(pr, *xy):
    pr.d.line([(xy[0], xy[1]), (xy[2], xy[3])], fill=RULE, width=1.7, caps=False)


def _two(pr, x, y, first, second=None):
    """A cell's lettering: the knob's name, under it a dot and what the key does."""
    pr.text((x, y), first, GEO, 17, INK, track=-.25, anchor="lm")
    if second:
        pr.d.ellipse([x, y + 16, x + 7, y + 23], fill=INK)
        pr.text((x + 11, y + 19.5), second, GEO, 17, INK, track=-.25, anchor="lm")


def _pedal(sc):
    pr, d = sc.print, sc.print.d
    x0, y0, w, h = PEDAL
    x1, y1 = x0 + w, y0 + h
    for x, a, b in ((VX[0], y0, HY2), (VX[1], y0, y1), (VX[2], y0, HY2), (VX[3], y0, y1)):
        _rule(pr, x, a, x, b)
    for y, a, b in ((HY1, x0, VX[3]), (HY2, x0, VX[3]), (SPLIT, VX[3], x1)):
        _rule(pr, a, y, b, y)
    for i, ((name, x, y), second) in enumerate(zip(TOP, SECOND)):
        _two(pr, CELL_X[i % 4] + 10, (HY1 if i < 4 else HY2) - 32, name.lower(), second)
    _two(pr, CELL_X[0] + 10, HY2 + 20, "activate")
    _two(pr, CELL_X[2] + 10, HY2 + 20, "macro hold")
    _two(pr, VX[3] + 10, SPLIT + 17, "macro")
    # the dots: holes through the face
    mask = Image.new("L", pr.im.size, 0)
    md = stomp3d.ScaledDraw(mask)
    for gy in range(8):
        for gx in range(8):
            cx, cy = DOTS[0] + (gx - 3.5) * DOT_P, DOTS[1] + (gy - 3.5) * DOT_P
            box = [cx - DOT_R, cy - DOT_R, cx + DOT_R, cy + DOT_R]
            d.ellipse(box, fill=(14, 14, 16))
            md.ellipse(box, fill=255)
    pr.raise_mask(mask, -100, 1.0)
    # the black name plate
    d.rounded_rectangle([471, 466, 650, 531], radius=5, fill=BLACK + (255,))
    pr.text((481, 482), "abbotz", GEO, 21, PALE, track=.2, anchor="lm", wide=True)
    pr.mark(gc_mark, 602, 510, 82, PALE)


def _deck(sc, widgets, heads, cols, rules, head_y, rect, rows, first):
    """A ruled sheet: a heading strip, then one row of cells per knob row. first = the rule under the headings."""
    pr = sc.print
    x0, y0, w, h = rect
    top = first if head_y < 100 else 108
    for x, t in zip(cols, heads):
        pr.text((x - (HEAD_DX if top != 108 else 64 if heads[0] == "box" else PAGE_WIN_W / 2 - PAGE_KX - 24), head_y), t, GEO, 20, INK if top == 108 else PALE, track=.2, anchor="lm")
    for x in rules:
        _rule(pr, x, top, x, y0 + h)
    for i in range(4):
        _rule(pr, x0, first + (rows[1] - rows[0]) * i, x0 + w, first + (rows[1] - rows[0]) * i)
    for c in widgets:
        if c.get("label") and c.get("label_at"):
            pr.text(c["label_at"], c["label"], GEO, 17.5, INK, track=-.25, anchor="lm")


def build(widgets):
    # the deck's heading strip: the same black plate as the pedal's name
    sc = _scene([_slab("pedal", PEDAL, FACE, .62, 4, top_jacks=[164, 375, 448, 518, 590]), _slab("deck", DECK, DECK_COL, .34, 4)], ridge_strips=True)
    _pedal(sc)
    sc.print.d.rounded_rectangle([681, 23, 1255, 71], radius=5, fill=BLACK + (255,))
    _deck(sc, widgets, ("echo", "choir", "out"), COLS, RULES, HEAD_Y, DECK, ROWS, 80)
    _hw(sc, widgets)
    return sc


def build_page(widgets, name, heads, cols, rules, title):
    rect = (24, 22, 1232, 590)
    sc = _scene([_slab(name, rect, DECK_COL, .34, 4)])
    pr = sc.print
    pr.d.rounded_rectangle([33, 31, 1247, 99], radius=5, fill=BLACK + (255,))
    pr.text((56, 65), "abbotz", GEO, 32, PALE, track=.2, anchor="lm", wide=True)
    pr.text((254, 65), title, GEO, 20, PALE, track=.2, anchor="lm", wide=True)
    _rule(pr, 24, 108, 1256, 108)
    pr.mark(gc_mark, 1186, 65, 84, PALE)
    _deck(sc, widgets, heads, cols, rules, 136, rect, PAGE_ROWS, 162)
    _hw(sc, widgets)
    return sc


PAGES = {"more": dict(heads=("echo and room", "moves", "tone"), cols=PAGE_COLS, rules=PAGE_RULES, title="the rest of the controls"),
         "keys": dict(heads=("box", "second functions", "time"), cols=PAGE_COLS, rules=PAGE_RULES, title="every switch"),
         "macro": dict(heads=("echo", "choir", "colour", "flip a switch"), cols=MACRO_COLS, rules=MACRO_RULES, title="how far the macro moves each control")}

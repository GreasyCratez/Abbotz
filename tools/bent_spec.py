"""bent_spec.py - Abbotz's BENT page: what goes on its board (drawn by tools/bent_board.py, the family's shared board; this
file only says what is on this plugin's board).

The board is the choir's workings: two delay memories, the vowel bank and the clock. The bends:
  SHUFFLE  the vowels stand in the wrong order    SOUR    the choir sings out of tune
  DRAG     the clock drags                        STUCK   the backward head stays in one place
  NO ROOM  the room goes missing for a while      HOWL    the formants ring
  INVERT   the Macro works backwards              BEND    the toggle that switches all of it in
Limewash white solder mask, dark slate print, a singing frog in the copper (the brief's bell is Phantomz's), REV GC-196.

Q-Links in COLUMNS; bent_board.py stays byte-identical to the family's master (layout registered at run time).
MIT, (c) 2026 GreasyCratez.
"""
from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["limewash"] = dict(sub=(202, 198, 186), pour=(220, 216, 204), hi=(230, 227, 216), hi2=(96, 108, 132), hatch=(120, 130, 152),
                            panel=(34, 42, 58), line=(36, 44, 60), dim=(64, 74, 94), edge=(112, 116, 124), bevel=(240, 237, 228))

_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "singingfrog":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    oval = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    for side in (-1, 1):
        oval(70 + side * 46, 112, 22, 16)                     # haunches
        oval(70 + side * 24, 132, 17, 6)                      # feet
    oval(70, 90, 46, 44)                                      # body
    oval(70, 54, 50, 34)                                      # head
    for side in (-1, 1):
        oval(70 + side * 27, 24, 17, 17)
        oval(70 + side * 27, 22, 10, 10, 0)
        oval(70 + side * 27, 22, 4.5, 4.5)
    oval(70, 62, 17, 19, 0)                                   # the mouth, wide open on an O
    oval(70, 73, 9, 6)
    d.arc([at(38, 74), at(102, 132)], 30, 150, fill=0, width=int(bb.P(4)))
    for k, (nx, ny) in enumerate(((140, 30), (156, 4))):      # two notes getting out
        oval(nx, ny + 22, 7, 5)
        d.line([at(nx + 6, ny + 22), at(nx + 6, ny), at(nx + 14, ny + 6)], fill=255, width=int(bb.P(3)))
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -----------------------------------------------------------------------------------------------------
def parts(d, lyr):
    _ = lyr
    d.rounded_rectangle([bb.P(486), bb.P(556), bb.P(954), bb.P(587)], radius=bb.P(10), fill=(34, 42, 58, 255))   # a slate plate under the white rev line
    for i, x in enumerate((468, 556, 644, 732)):                                    # the memories
        bb.dip(d, x, 116, 8, 70, 40, ("RAM", "%d" % (i + 1)), socket=False, print_size=13)
    for xy, t in (((600, 162), "FIVE VOWELS, TWO VOICES"), ((446, 74), "out of tune"), ((478, 512), "wrong order"), ((800, 512), "drags!"), ((862, 290), "gone")):
        bb.silk_text(d, xy, t, 17, fill=(36, 44, 60, 255), bold=True, anchor="mm")
    for k in range(17):                                                             # a row of notes
        px, py = 452 + 23 * k, 204 + (18 if k % 4 in (1, 2) else 0)
        r = 2.5 + k * .2
        d.ellipse([bb.P(px - r), bb.P(py - r), bb.P(px + r), bb.P(py + r)], fill=(52, 62, 84, 255))
    bb.dip(d, 478, 470, 8, 80, 34, ("VOWEL",), socket=False, print_size=13)
    bb.dip(d, 800, 470, 8, 80, 34, ("CLOCK",), socket=False, print_size=13)
    bb.trimpot(d, 806, 260, 28, 65)
    bb.ceramic(d, 472, 300, 13, "1n")
    bb.glass_diode(d, 470, 380, (206, 110, 44), (30, 30, 30))
    bb.film_box(d, 788, 350, 50, 26, "HOWL")


SPEC = dict(
    mask="limewash",
    title="ABBOTZ",
    rev="REV GC-196",
    mascot=("singingfrog", 556, 262, 1.0),
    seed=196,
    top=[
        dict(kind="knob", param="Shuffle", name="Shuffle", pad_dx=LPAD, to=(440, 470), path=[lpad(0), (384, lpad(0)[1]), (384, 450), (404, 470), (440, 470)]),
        dict(kind="knob", param="Sour", name="Sour", pad_dx=LPAD, to=(433, 116), path=[lpad(1), (366, lpad(1)[1]), (366, 132), (382, 116), (433, 116)]),
        dict(kind="knob", param="Drag", name="Drag", pad_dx=LPAD, to=(459, 300), path=[lpad(2), (366, lpad(2)[1]), (402, 300), (459, 300)]),
        dict(kind="knob", param="Stuck Rev", name="Stuck Rev", pad_dx=LPAD, to=(452, 380), path=[lpad(3), (366, lpad(3)[1]), (400, 380), (452, 380)]),
    ],
    bottom=[
        dict(kind="knob", param="No Room", name="No Room", pad_dx=RPAD, to=(806, 246), path=[rpad(0), (906, rpad(0)[1]), (906, 230), (890, 246), (806, 246)]),
        dict(kind="knob", param="Howl", name="Howl", pad_dx=RPAD, to=(838, 470), path=[rpad(1), (936, rpad(1)[1]), (936, 454), (920, 470), (838, 470)]),
        dict(kind="knob", param="Invert", name="Invert", pad_dx=RPAD, to=(813, 350), path=[rpad(2), (920, rpad(2)[1]), (890, 350), (813, 350)]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(504, 116), (522, 116)], [(592, 116), (610, 116)], [(680, 116), (698, 116)],
        [(518, 470), (760, 470)],
        [(486, 300), (540, 300), (560, 320)],
        [(792, 260), (760, 260), (730, 290)],
        [(762, 350), (720, 350)],
    ],
    vias=[(560, 320), (730, 290)],
    parts=parts,
    tape=[],
    wires=[((478, 500), (620, 540), (720, 420), (788, 366), (70, 90, 130))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 50, 5),
    notes=[],
    arrows=[],
    skulls=[(650, 514, 11)],
    stars=[(560, 52), (930, 560)],
    tag=(744, 512),
    legend=(574, 566),
)

PRODUCT = "Abbotz"
TABS = ["PEDAL", "MORE", "KEYS", "MACRO", "BENT"]
ACTIVE = 4
DEMO = {"Shuffle": (0.35, "35 %"), "Sour": (0.5, "50 %"), "Drag": (0.15, "15 %"), "Stuck Rev": (0.0, "0 %"),
        "No Room": (0.6, "60 %"), "Howl": (0.45, "45 %"), "Invert": (0.2, "20 %"), "Bend": (1, "")}

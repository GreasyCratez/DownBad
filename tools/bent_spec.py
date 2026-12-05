"""bent_spec.py - DownBad's BENT page: what goes on the pink board (drawn by tools/bent_board.py).

The board is the pedal's digital heart: U1 (clock + DSP) with its crystal Y1 and the clock selector SW1, the loop RAM
U2 and the wet RAM U3, the GLUE op-amp U4 and the jack pads. The bends:
  HOP       a loose wire on SW1's wiper                -> the clock jumps to other steps and back
  WARBLE    a wobbly trimmer across the crystal         -> vibrato and drift on everything clocked
  HOWL      an alligator lead from OUT back to IN       -> feedback held at the edge by GLUE
  BLEED     a bodge wire across the two RAMs' data      -> loop and wet leak into each other
  FRY       a pot in series with U4's supply            -> lopsided, gated, sputtering fuzz
  HICCUP    two brass contacts on U2's write line       -> the output skips and repeats little chunks
  HOP MODE  where HOP's wire lands (5ths / Oct / Chaos)
  BEND      the toggle that switches all of it in (down = the stock pedal)
"""

import bent_board as bb

U1 = (560, 300)
Y1 = (318, 226)
SW1 = (172, 238)
U2 = (930, 278)
U3 = (930, 362)
U4 = (300, 352)
JIN = (690, 222)
JOUT = (812, 222)


def parts(d, lyr):
    _ = lyr
    bb.dip(d, U1[0], U1[1], 40, 236, 62, ["DOWNBAD", "CLOCK+DSP"], print_size=15)
    bb.silk_text(d, (U1[0] - 118, U1[1] + 54), "U1", 15)
    bb.crystal(d, Y1[0], Y1[1], "24.576")
    bb.silk_text(d, (Y1[0] - 30, Y1[1] - 32), "Y1", 15)
    bb.ceramic(d, Y1[0] - 52, Y1[1] + 40, 10, "22p")
    bb.ceramic(d, Y1[0] + 52, Y1[1] + 40, 10, "22p")
    bb.trimpot(d, 452, 210, 26, 40)                     # WARBLE trimmer
    bb.silk_text(d, (430, 176), "VR2", 13)
    bb.pot(d, SW1[0], SW1[1], 24, "CLK SEL")            # the clock selector (HOP)
    bb.dip(d, U2[0], U2[1], 28, 170, 46, ["62256", "LOOP RAM"], print_size=13)
    bb.dip(d, U3[0], U3[1], 28, 170, 46, ["62256", "WET RAM"], print_size=13)
    bb.silk_text(d, (U2[0] - 84, U2[1] - 46), "U2", 13)
    bb.silk_text(d, (U3[0] - 84, U3[1] + 36), "U3", 13)
    bb.dip(d, U4[0], U4[1], 8, 62, 34, ["TL072"], print_size=12)
    bb.silk_text(d, (U4[0] - 30, U4[1] - 40), "U4 GLUE", 12)
    bb.pot(d, 150, 410, 24, "FRY")
    bb.electrolytic(d, 226, 410, 14, "C9 47u")
    for (x, y), name in ((JIN, "IN"), (JOUT, "OUT")):
        bb.solder_joint(d, x, y, 9)
        bb.silk_text(d, (x - 12, y + 14), name, 13)
    bb.body_contact(d, 430, 424)                        # HICCUP: on U2's write-enable line
    bb.body_contact(d, 486, 424)
    bb.resistor(d, 700, 780, 300)
    bb.silk_text(d, (720, 276), "R12", 13)
    bb.film_box(d, 650, 400, 46, 20, "100n")


def on_tape(d, lyr):
    _ = lyr
    # HOP MODE: the three landing spots for HOP's wire, taped down
    for x in (1128, 1176, 1224):
        bb.leads(d, (x - 14, 458), (x + 14, 458), 2.4)
        bb.solder_joint(d, x - 14, 458, 4)
        bb.solder_joint(d, x + 14, 458, 4)


PRODUCT = "DownBad"
TABS = ["PEDAL", "HIDDEN", "DIPS", "MIDI", "BENT"]
ACTIVE = 4
DEMO = {"Hop": (0.4, "40 %"), "Warble": (0.25, "25 %"), "Howl": (0.0, "Off"), "Bleed": (0.55, "55 %"),
        "Fry": (0.3, "30 %"), "Hiccup": (0.6, "60 %"), "Hop Mode": (0, ""), "Bend": (1, "")}

SPEC = dict(
    mask="pink",
    title="DOWNBAD",
    rev="REV GC-12",
    mascot=("cloud", 1050, 300, 0.7),
    seed=17,
    top=[
        dict(kind="knob", param="Hop", name="Hop", to=(SW1[0], SW1[1] - 26), pad_dx=148),
        dict(kind="knob", param="Warble", name="Warble", to=(452, 190)),
        dict(kind="knob", param="Howl", name="Howl", to=(JOUT[0], JOUT[1] - 10)),
        dict(kind="knob", param="Bleed", name="Bleed", to=(U2[0] + 70, U2[1] - 26)),
    ],
    bottom=[
        dict(kind="knob", param="Fry", name="Fry", to=(150, 436)),
        dict(kind="knob", param="Hiccup", name="Hiccup", to=(458, 440)),
        dict(kind="seg", param="Hop Mode", name="Hop Mode", options=["5ths", "Oct", "Chaos"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(Y1[0] + 30, Y1[1]), (420, 226), (440, 246), (442, 270)],     # Y1 -> U1
        [(684, 290), (760, 290), (780, 270), (842, 270)],                # U1 <-> U2 bus
        [(684, 310), (770, 310), (790, 330), (790, 354), (842, 354)],    # U1 <-> U3 bus
        [(442, 330), (380, 352), (334, 352)],                            # U1 -> U4 (glue)
        [(240, 410), (268, 410), (280, 370)],                            # supply -> U4
        [(JIN[0], JIN[1] + 8), (JIN[0], 262), (660, 262), (660, 270)],   # IN -> U1
    ],
    parts=parts,
    tape=[(1176, 456, 150, 36, -0.5, 31)],
    on_tape=on_tape,
    wires=[
        ((SW1[0] + 16, SW1[1]), (230, 170), (360, 160), (472, 270), (236, 236, 236)),     # HOP: loose wiper -> U1 clock pin
        ((466, 210), (480, 240), (380, 250), (Y1[0] + 24, Y1[1] + 4), (240, 200, 40)),    # WARBLE: trimmer across Y1
        ((1000, 290), (1060, 300), (1060, 350), (1000, 362), (60, 160, 236)),             # BLEED: U2 data -> U3 data
        ((150, 392), (170, 340), (240, 330), (U4[0] - 20, U4[1] - 12), (226, 50, 50)),    # FRY: pot -> U4 supply
    ],
    leads=[(JIN, JOUT, -70, -110, (220, 40, 40), 70)],
    glue=[(384, 206, 18, 12)],
    kapton=[(560, 384, 34, 16, 18, 21)],
    sticker=(1186, 206),
    notes=[
        (60, 164, "loose wiper", 19, -3),
        (506, 172, "wiggly crystal", 19, 2),
        (716, 150, "out -> in", 19, -2),
        (1004, 186, "crosstalk", 18, 4),
        (196, 448, "starve the glue", 19, -4),
        (510, 412, "tap here", 19, 3),
        (1120, 410, "5ths  oct  chaos", 17, -2),
    ],
    arrows=[[(560, 430), (530, 432), (500, 428)]],
    skulls=[(1150, 160, 10)],
    stars=[(70, 262), (1244, 446)],
    tag=(1000, 440),
    legend=(600, 436),
)

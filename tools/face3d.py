"""DownBad's PEDAL / HIDDEN page as a stomp3d scene (0.3.0): the artwork, the hardware, in the flat page's own positions.
The crimson pedal with its orange sun and the charcoal hidden-options panel lie side by side on the desk. make_skin.py
--scene exports it, tools/stomp3d/bake.py bakes it into tools/chassis/. MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin  # noqa: E402

K = stomp3d.K
SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")

FACE = (10, 6, 612, 616)
HID = (658, 6, 612, 616)
STRIP = 204
# the pedal
K1Y, K2Y = 67, 232
KNOB, CLOCK_KNOB = 82, 72
NAME_DY, WIN_DY = 51, 79                 # printed name / value window centres below a knob's centre
WIN_W, WIN_H = 108, 27
TOG_Y, LEG_Y = 380, 424                  # the toggles and the words under them
LET_Y = 472                              # DOWNBAD, centre line
LED_Y, FS_Y, FS = 520, 574, 72
PRE_Y, LIVE_Y = 568, 526
# the hidden panel (its knobs are a little smaller and lower: EVEN and FLAT stand above them)
HK1Y, HK2Y, HKNOB = 83, 241, 72
HNAME_DY, HWIN_DY, HWIN_H = 46, 72, 25
HTOG_Y, HLEG_Y = 382, 424
SMALL_Y, SMALL = 511, 62                 # VOLUME and RAMP SPEED
KEY_Y, KEY = 555, 104

RED, RED_LO = (206, 34, 58), (158, 18, 42)
MAROON = (84, 6, 22)
PRINT = (255, 240, 236)
SUN_STOPS = ((0.0, (255, 190, 108)), (.30, (250, 150, 76)), (1.0, (234, 96, 50)))
HID_C, HID_LO = (58, 58, 63), (34, 34, 38)
HTEXT = (242, 238, 238)
HLINE = (196, 192, 196)
ACC = (255, 152, 78)
RUST = (122, 54, 32)


def cx(panel, col):
    return panel[0] + STRIP // 2 + STRIP * col


def drop(d, x, y, s, fill):
    d.ellipse([x - s * .5, y - s * .1, x + s * .5, y + s * .9], fill=fill)
    d.polygon([(x - s * .47, y + s * .32), (x, y - s * .75), (x + s * .47, y + s * .32)], fill=fill)


def ring(d, x, y, s, fill, w=2.5):
    d.arc([x - s * .55, y - s * .55, x + s * .55, y + s * .55], 300, 230, fill=fill, width=w)


def ramp(size, y0, y1, stops):
    """A vertical colour ramp, page size, between flat rows y0 and y1."""
    col = Image.new("RGB", (1, size[1]))
    for y in range(size[1]):
        t = min(1.0, max(0.0, (y / K - y0) / (y1 - y0)))
        for (a, c), (b, e) in zip(stops, stops[1:]):
            if t <= b:
                f = (t - a) / (b - a)
                col.putpixel((0, y), tuple(int(c[i] + (e[i] - c[i]) * f) for i in range(3)))
                break
    return col.resize(size)


def disc(size, x, y, r):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).ellipse([(x - r) * K, (y - r) * K, (x + r) * K, (y + r) * K], fill=255)
    return m


def slab_clip(size, s, inset, radius):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).rounded_rectangle([v * K for v in (s[0] + inset, s[1] + inset, s[0] + s[2] - inset, s[1] + s[3] - inset)], radius=radius * K, fill=255)
    return m


def word_mask(size, s, path, px, x, y, track, stroke=0.0):
    """Letter-spaced word as a page-size mask, cap height centred on y."""
    f = ImageFont.truetype(path, int(px * K))
    ws = [f.getlength(c) for c in s]
    tot = sum(ws) + track * K * (len(s) - 1)
    b = f.getbbox("H")
    m = Image.new("L", size, 0)
    d = ImageDraw.Draw(m)
    u, v = x * K - tot / 2, y * K - (b[1] + b[3]) / 2
    for c, w in zip(s, ws):
        d.text((u, v), c, font=f, fill=255, stroke_width=int(stroke * K), stroke_fill=255)
        u += w + track * K
    return m


def ink(pr, colour, mask):
    im = Image.new("RGBA", pr.im.size, tuple(colour) + (255,))
    im.putalpha(mask)
    pr.im.alpha_composite(im)


def sun(pr, panel, x, y, r, stops, line, clip, halo, step=8, wmax=3.0):
    """The striped retro sun: a soft glow on the enamel, a peach-to-orange disc, print lines that swell toward the horizon."""
    size = pr.im.size
    m = ImageChops.multiply(disc(size, x, y, r), clip)
    with pr.layer(opacity=halo, blur=16, mask=clip) as d:
        d.ellipse([x - r - 8, y - r - 8, x + r + 8, y + r + 8], fill=tuple(stops[0][1]) + (255,))
    art = ramp(size, y - r, panel[1] + panel[3], stops).convert("RGBA")
    art.putalpha(m)
    pr.im.alpha_composite(art)
    n = int((panel[1] + panel[3] - (y - r)) / step)
    with pr.layer(opacity=.42, mask=m) as d:
        for k in range(n + 1):
            yy, w = y - r + step * k + 5, 1.0 + (wmax - 1.0) * k / n
            d.rectangle([x - r, yy - w / 2, x + r, yy + w / 2], fill=tuple(line) + (255,))
    with pr.layer(opacity=.8, mask=clip) as d:                                      # a bright rim, as if printed last
        d.ellipse([x - r, y - r, x + r, y + r], outline=tuple(line) + (255,), width=2.0)


def build(widgets):
    """widgets = make_skin.face_widgets(): every live control in flat positions."""
    sc = stomp3d.Scene(
        slabs=[dict(id="face", rect=list(FACE), height=.95, radius=30, color=RED, color2=RED_LO, finish="gloss",
                    jacks=[[-1, 330], [-1, 440], [1, 330], [1, 440]], dips=[[148, 300], [332, 484]]),
               dict(id="hidden", rect=list(HID), height=.42, radius=24, color=HID_C, color2=HID_LO, finish="powder", bevel=.07)],
        styles={"black": dict(shape="dome", height=.30, skirt=(40, 38, 42), cap_color=(30, 29, 32), cap=.76, rough=.34, coat=.35)})
    pr = sc.print
    size = pr.im.size
    c0, c1, c2 = (cx(FACE, c) for c in range(3))
    # ---- the pedal: the sun coming up behind the word
    clip = slab_clip(size, FACE, 9, 24)
    sun(pr, FACE, c1, 694, 300, SUN_STOPS, (255, 214, 150), clip, .30)
    # DOWNBAD: a solid block shadow falling down right, the white face on top, slightly raised
    face = word_mask(size, "DOWNBAD", SEMI, 77, c1 - 2, LET_Y - 1, 6.5, 1.0)
    block = face.filter(ImageFilter.MaxFilter(3))
    for k in range(1, int(5.5 * K)):
        block = ImageChops.lighter(block, ImageChops.offset(face, k, k))
    ink(pr, MAROON, block)
    ink(pr, (255, 250, 245), face)
    pr.raise_mask(face, 70)
    bb = face.getbbox()
    pr.note("DOWNBAD", (bb[0] / K, bb[1] / K, bb[2] / K + 5, bb[3] / K + 5), None, PRINT, wide=True)
    # channel frames and names
    d = pr.d
    for c in (c0, c2):
        d.rounded_rectangle([c - 90, 15, c + 90, 332], radius=26, outline=(255, 206, 202), width=2.4)
    for c, r, t in ((0, 0, "TIME"), (0, 1, "MODIFY"), (1, 0, "MIX (RAMP)"), (1, 1, "CLOCK"), (2, 0, "LENGTH"), (2, 1, "MODIFY")):
        pr.text((cx(FACE, c), (K1Y, K2Y)[r] + NAME_DY + (15 if t == "CLOCK" else 0)), t, SEMI, 23, PRINT, track=1.8)
    drop(d, c0 - 56, K2Y + NAME_DY - 2, 13, PRINT)
    ring(d, c2 - 60, K2Y + NAME_DY, 16, PRINT, 3)
    # clock scale: each name at the centre of its step's range
    for t, v in zip(("2k", "3k", "4k", "6k", "8k", "12k", "16k", "24k", "32k", "48k", "64k"), (2, 10, 22, 34.5, 47, 61.5, 76.5, 89.5, 102.5, 115.5, 124.5)):
        a = math.radians(-150 + 300 * v / 127)
        s, k = math.sin(a), -math.cos(a)
        pr.text((c1 + s * (74 if k > .5 else 69), K2Y + k * 55), t, SEMI, 17.5, PRINT, track=.2)
    # on the sun the small print is maroon
    pr.text((c1 - 1, 606), "PRESET", SEMI, 17.5, MAROON, track=1)
    drop(d, c0 - 58, FS_Y + 22, 13, MAROON)
    ring(d, c2 + 60, FS_Y + 24, 17, MAROON, 3)
    pr.mark(gc_mark, c1 - 69, 594, 56, MAROON)
    # ---- the hidden panel: charcoal, a rust sun, orange print
    clip = slab_clip(size, HID, 6, 19)
    c0, c1, c2 = (cx(HID, c) for c in range(3))
    sun(pr, HID, c1, 732, 230, ((0.0, (128, 58, 32)), (1.0, (92, 38, 25))), (184, 92, 52), clip, .22, wmax=2.4)
    d = pr.d
    d.rounded_rectangle([HID[0] + 6, HID[1] + 6, HID[0] + HID[2] - 6, HID[1] + HID[3] - 6], radius=19, outline=(150, 82, 50), width=1.2)
    for c in (1, 2):
        for y in range(28, 446, 9):
            if (c == 1 and abs(y - (HK1Y - 23)) < 10) or (c == 2 and abs(y - (HK2Y + 32)) < 10):     # clear of + PITCH and DESTROY
                continue
            d.ellipse([HID[0] + STRIP * c - 1.1, y, HID[0] + STRIP * c + 1.1, y + 2.2], fill=(128, 124, 128))
    pr.text((HID[0] + 23, 530), "HIDDEN OPTIONS", SEMI, 17.5, ACC, track=3.4, angle=90)
    for x, names in ((c0, ("CROSS", "EQ", "SYNC")), (c1, ("BALANCE", "GLUE", "SPREAD SOLO")), (c2, ("FADE", "BLEND", "CROSS INPUT"))):
        pr.text((x, HK1Y + HNAME_DY), names[0], SEMI, 20, HTEXT, track=1.4)
        pr.text((x, HK2Y + HNAME_DY), names[1], SEMI, 20, HTEXT, track=1.4)
        pr.text((x, HTOG_Y - 38), names[2], SEMI, 19, HTEXT, track=1.6)
    for s in (-1, 1):                                                    # cross: one channel moves the other
        d.line([(c0 - 70, HK1Y + 4 + 10 * s), (c0 - 53, HK1Y + 4 - 10 * s)], fill=HLINE, width=2.4)
    pr.note("cross icon", (c0 - 70, HK1Y - 6, c0 - 53, HK1Y + 14))
    pr.text((c0 + 67, HK1Y - 42), "AMP", SEMI, 17.5, HLINE, track=.6)
    pr.text((c0 + 67, HK1Y - 23), "+ PITCH", SEMI, 17.5, HLINE, track=.4)
    pr.text((c0 - 64, HK2Y + 32), "DARK", SEMI, 17.5, HLINE, track=.6)
    pr.text((c0, HK2Y - 60), "FLAT", SEMI, 17.5, ACC, track=.8)
    pr.text((c0 + 64, HK2Y + 32), "THIN", SEMI, 17.5, HLINE, track=.6)
    pr.text((c1, HK1Y - 58), "EVEN", SEMI, 17.5, ACC, track=.8)
    drop(d, c1 - 56, HK1Y + 26, 12, HLINE)
    ring(d, c1 + 56, HK1Y + 30, 16, HLINE, 2.6)
    x, y = c1 - 60, HK2Y + 24                                            # glue: a drip from a bar
    d.rounded_rectangle([x - 8, y - 12, x + 8, y - 8.5], radius=1.5, fill=HLINE)
    drop(d, x, y + 1, 11, HLINE)
    pr.note("glue icon", (x - 8, y - 12, x + 8, y + 11))
    pr.text((c1 + 63, HK2Y + 32), "DESTROY", SEMI, 17.5, ACC, track=.3)
    for k, (dx, dy) in enumerate(((-38, 38), (-58, 2), (-32, -47), (32, -47), (58, -10), (55, 13))):     # fade: dots grow to "no fade"
        r = 2.2 + k * .7
        d.ellipse([c2 + dx - r, HK1Y + dy - r, c2 + dx + r, HK1Y + dy + r], fill=HLINE)
        pr.note("fade dot %d" % k, (c2 + dx - r, HK1Y + dy - r, c2 + dx + r, HK1Y + dy + r))
    pr.text((c2 + 62, HK1Y + 35), "NO FADE", SEMI, 17.5, HLINE, track=0)
    pr.text((c2 - 64, HK2Y + 32), "NONE", SEMI, 17.5, HLINE, track=.6)
    pr.text((c2 + 64, HK2Y + 32), "FULL", SEMI, 17.5, HLINE, track=.6)
    pr.text((c0, KEY_Y - 67), "WET HOLD", SEMI, 18, HTEXT, track=1.6)
    pr.text((c2, KEY_Y - 67), "LOOP HOLD", SEMI, 18, HTEXT, track=1.6)
    pr.text((c1 - 47, SMALL_Y - 53), "VOLUME", SEMI, 17.5, HTEXT, track=.8)
    pr.text((c1 + 47, SMALL_Y - 53), "RAMP SPEED", SEMI, 17.5, HTEXT, track=.3)
    pr.text((c1 - 1, 600), "VOLUME = HOLD LOOP + MIX", SEMI, 17.5, (255, 214, 180), track=.2)
    for x in (c0, c2):                                                   # keeps LOOP>WET and WET>LOOP apart
        d.line([(x, HLEG_Y - 7), (x, HLEG_Y + 7)], fill=(150, 146, 150), width=1.6)
    # ---- hardware from the live table
    on_face = lambda w: w["cx"] < 640  # noqa: E731
    skin.scene(sc, widgets, SEMI, window=lambda w: (74, 6, 20) if on_face(w) else (16, 15, 17),
               rim=lambda w: (150, 30, 48) if on_face(w) else (96, 92, 96), key=(34, 32, 35))
    return sc

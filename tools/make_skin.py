#!/usr/bin/env python3
"""DownBad skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

Five tabs (function keys):
  PEDAL   the pedal face in its red finish, three vertical strips like the real enclosure: wet channel (TIME, MODIFY,
          SOUP/RELAY/FLIP, footswitch), centre (MIX, CLOCK, routing, preset toggle), micro-looper (LENGTH, MODIFY,
          BURST/RADIO/MASK, footswitch); the orange sun and the DOWNBAD lettering across the bottom. Each strip is one
          Q-Link bank (a column of four), as on MoodRing. To its right the HIDDEN OPTIONS panel in the dark "ink"
          finish, drawn place-for-place like the pedal's hidden menu.
  HIDDEN  the same screen; the Q-Links now drive the three hidden columns (one bank each).
  DIPS    the two red dip switch banks (CONTROL, CUSTOMIZE) as on the pedal's top edge: touch switches, and four Q-Link
          rows of four adjacent switches.
  MIDI    volume, clock divisions, expression (one Q-Link row), MIDI channel, EQ target, tap tempo, MIDI clock, preset
          save, the CC chart.
  BENT    the circuit-bent board (tools/bent_board.py + tools/bent_spec.py): pink mask, rain cloud, REV GC-12.

One layout table (WIDGETS) drives both the TUI.json and the preview renders, so the previews show exactly the
geometry the MPC gets (text is approximate: the MPC draws labels in Titillium Web).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, menu_overlay_data, overlay_component)
import bent_board  # noqa: E402  the BENT page, shared look across the GreasyCratez family
import bent_spec   # noqa: E402

FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
FONT_MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")

# ------------------------------------------------------------------------------------------------------------------
# Parameters: a mirror of src/bad_params.h (checked against build/params.json)
# ------------------------------------------------------------------------------------------------------------------
PARAMS = ["Volume",
          "Time", "Modify Wet", "Wet Mode", "Wet On", "Mix", "Clock", "Routing", "Preset",
          "Length", "Modify Loop", "Loop Mode", "Loop On",
          "Cross", "EQ", "Sync", "Freeze", "Balance", "Glue", "Spread Solo", "Ramp Speed",
          "Fade", "Blend", "Cross Input", "Overdub",
          "Ramp Time", "Ramp Mod W", "Ramp Clock", "Ramp Mod L", "Ramp Length", "Bounce", "Sweep", "Polarity",
          "Miso", "Spread", "Dry Kill", "Trails", "Latch", "Half", "Smooth", "Dry Glue",
          "MIDI Clock", "Ramping", "Clk Div Wet", "Clk Div Loop", "Tap", "Expression", "Exp Active", "MIDI Ch",
          "Save Left", "Save Right", "EQ Target",
          "Hop", "Warble", "Howl", "Bleed", "Fry", "Hiccup", "Hop Mode", "Bend",
          "Step Rate"]                                       # appended 0.2.0 (MIDI page)
P = {n: i for i, n in enumerate(PARAMS)}
DIVS = ["1/32", "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/2", "1/1"]
CHOICES = {"Wet Mode": ["Soup", "Relay", "Flip"], "Routing": ["In", "In+Loop", "Loop"], "Preset": ["Left", "Live", "Right"],
           "Loop Mode": ["Burst", "Radio", "Mask"], "Sync": ["Loop>Wet", "Off", "Wet>Loop"],
           "Spread Solo": ["Wet", "Both", "Loop"], "Cross Input": ["Wet>Loop", "Input", "Loop>Wet"],
           "Sweep": ["Bottom", "Top"], "Polarity": ["Fwd", "Rev"], "MIDI Clock": ["Ignore", "Follow"], "Ramping": ["Stop", "Run"],
           "Clk Div Wet": DIVS, "Clk Div Loop": DIVS, "EQ Target": ["Wet", "Both", "Loop"], "Hop Mode": ["5ths", "Oct", "Chaos"]}
BOOLS = ["Wet On", "Loop On", "Freeze", "Overdub", "Ramp Time", "Ramp Mod W", "Ramp Clock", "Ramp Mod L", "Ramp Length",
         "Bounce", "Miso", "Spread", "Dry Kill", "Trails", "Latch", "Half", "Smooth", "Dry Glue", "Tap", "Exp Active",
         "Save Left", "Save Right", "Bend"]


def H(name):
    return "Parameter %d" % P[name]


# ------------------------------------------------------------------------------------------------------------------
# Palette: the face is the red finish, the hidden panel the dark "ink" finish; both carry the orange sun
# ------------------------------------------------------------------------------------------------------------------
BODY = (214, 38, 66)          # red enclosure
BODY_HI = (232, 62, 88)
BODY_LO = (178, 22, 50)
PRINT = (255, 238, 236)       # white print on red
PRINT_SOFT = (255, 196, 198)
PRINT_DARK = (96, 8, 26)      # dark red print (small marks)
SUN_HI = (255, 196, 120)      # the sun: peach to orange
SUN = (250, 138, 64)
SUN_LO = (236, 92, 52)
SUN_STRIPE = (255, 222, 170)
LETTER = (255, 250, 246)
INK_TOP, INK_BOT = (66, 66, 72), (40, 40, 45)   # ink enclosure
HID_LINE = (150, 150, 158)
HID_TEXT = (238, 236, 240)
HID_ACCENT = (250, 138, 64)
DIP_RED = (204, 40, 46)
DIP_RED_HI = (228, 70, 70)
DIP_RED_LO = (140, 22, 28)
SIDE = (150, 22, 44)          # enclosure side (DIP and MIDI tabs)
RED_LED = (255, 64, 56)
GREEN_LED = (90, 255, 140)
BG_TOP, BG_BOT = (34, 14, 20), (14, 6, 10)
W, HT = 1280, 628
SS = 4

# Geometry: two enclosures side by side, three 204 px strips each
FACE_X, HID_X, PANEL_W, STRIP = 10, 658, 612, 204
K1Y, K2Y = 68, 226            # knob centres
KNOB = 92
CLOCK_KNOB = 84
TOG_Y = 376
LET_Y = 470                   # the DOWNBAD lettering (centre line)
LED_Y = 524
FS_Y = 578
FS = 80
HID_BTN_Y = 560               # FREEZE / OVERDUB buttons
SMALL_Y = 500                 # VOLUME and RAMP SPEED (hidden panel, centre strip)
SMALL = 62
NAME_DY, PILL_DY = 10, 22     # printed name centre / value pill top, below the knob's bottom edge
CLOCK_NAME_DY, CLOCK_PILL_DY = 24, 36


def cx_of(panel_x, col):
    return panel_x + STRIP // 2 + STRIP * col


def font(path, size):
    return ImageFont.truetype(path, size)


def rgba(rgb, a=255):
    return tuple(rgb) + (a,)


def argb(rgb, a=255):
    return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])


def mix(c1, c2, t):
    return tuple(int(round(c1[i] + (c2[i] - c1[i]) * t)) for i in range(3))


def tracked(d, xy, text, fnt, fill, track=1.5, anchor="mm"):
    """Text with letter spacing. anchor 'mm' = centred on xy."""
    widths = [d.textlength(ch, font=fnt) for ch in text]
    total = sum(widths) + track * (len(text) - 1)
    x = xy[0] - total / 2 if anchor[0] == "m" else (xy[0] - total if anchor[0] == "r" else xy[0])
    asc, desc = fnt.getmetrics()
    y = xy[1] - (asc + desc) / 2 + desc * 0.35 if anchor[1] == "m" else xy[1]
    for ch, w_ in zip(text, widths):
        d.text((x, y), ch, font=fnt, fill=fill)
        x += w_ + track
    return total


def rotated_text(text, fnt, fill, track=1.5, pad=4):
    """Text rotated 90 degrees counter-clockwise (reads bottom to top), as an RGBA image."""
    tmp = ImageDraw.Draw(Image.new("RGBA", (4, 4)))
    widths = [tmp.textlength(ch, font=fnt) for ch in text]
    total = int(sum(widths) + track * (len(text) - 1)) + 2 * pad
    asc, desc = fnt.getmetrics()
    im = Image.new("RGBA", (total, asc + desc + 2 * pad), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    tracked(d, (pad, pad), text, fnt, fill, track, anchor="lt")
    return im.rotate(90, expand=True, resample=Image.BICUBIC)


def downsample(im, w, h):
    return im.resize((w, h), Image.LANCZOS)


def radial(size, inner, outer, centre=(0.5, 0.5), power=1.0):
    """RGB radial gradient image (size x size)."""
    im = Image.new("RGB", (size, size))
    px = im.load()
    cx, cy = centre[0] * size, centre[1] * size
    r = size / 2
    for y in range(size):
        for x in range(size):
            t = min(1.0, math.hypot(x - cx, y - cy) / r) ** power
            px[x, y] = mix(inner, outer, t)
    return im


def linear(w, h, c1, c2, angle_deg=90):
    """Linear gradient; angle 90 = top to bottom, 0 = left to right, 45 = top-left to bottom-right."""
    im = Image.new("RGB", (w, h))
    px = im.load()
    a = math.radians(angle_deg)
    dx, dy = math.cos(a), math.sin(a)
    proj = [x * dx + y * dy for x, y in ((0, 0), (w, 0), (0, h), (w, h))]
    lo, hi = min(proj), max(proj)
    for y in range(h):
        for x in range(w):
            px[x, y] = mix(c1, c2, (x * dx + y * dy - lo) / (hi - lo))
    return im


def circle_mask(size, r, cx=None, cy=None):
    m = Image.new("L", (size, size), 0)
    cx = size / 2 if cx is None else cx
    cy = size / 2 if cy is None else cy
    ImageDraw.Draw(m).ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)
    return m


# ------------------------------------------------------------------------------------------------------------------
# Hardware pieces
# ------------------------------------------------------------------------------------------------------------------
def knob_strip(size, frames=127, dark=False, sweep=300.0):
    """The pedal's knob: black, knurled skirt, a satin top with a soft sheen and a white pointer line (fixed
    top-left lighting, only the pointer turns)."""
    big = size * SS
    base = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    sh = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([big * 0.05, big * 0.10, big * 0.97, big * 1.0], fill=(30, 0, 8, 150 if not dark else 200))
    base = Image.alpha_composite(base, sh.filter(ImageFilter.GaussianBlur(big * 0.035)))
    c, cy = big / 2, big * 0.48
    rim_r = big * 0.46
    rim = linear(big, big, (78, 78, 84), (10, 10, 12), 55)
    base.paste(rim, (0, 0), circle_mask(big, rim_r, c, cy))
    d = ImageDraw.Draw(base)
    d.ellipse([c - rim_r, cy - rim_r, c + rim_r, cy + rim_r], outline=(0, 0, 0, 255), width=int(SS * 1.2))
    # knurling: fine ridges all round the skirt, lit on the top-left
    for k in range(60):
        a = 2 * math.pi * k / 60
        r0, r1 = rim_r * 0.80, rim_r * 0.985
        lit = math.cos(a + 2.4)
        col = (150, 150, 158, int(40 + 70 * max(0.0, lit))) if k % 2 == 0 else (0, 0, 0, 120)
        d.line([(c + math.cos(a) * r0, cy + math.sin(a) * r0), (c + math.cos(a) * r1, cy + math.sin(a) * r1)], fill=col, width=SS)
    top_r = big * 0.33
    top = radial(big, (64, 64, 70), (18, 18, 20), centre=(0.40, 0.36), power=0.9)
    base.paste(top, (0, 0), circle_mask(big, top_r, c, cy))
    d = ImageDraw.Draw(base)
    d.ellipse([c - top_r, cy - top_r, c + top_r, cy + top_r], outline=(96, 96, 104, 200), width=int(SS * 1.0))
    d.arc([c - top_r - SS * 2, cy - top_r - SS * 2, c + top_r + SS * 2, cy + top_r + SS * 2], 200, 330, fill=(255, 255, 255, 70), width=SS * 2)
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    for fi in range(frames):
        v = fi / (frames - 1)
        ang = math.radians(-90 - sweep / 2 + sweep * v)   # 0 = 3 o'clock; -90 = 12 o'clock
        im = base.copy()
        dd = ImageDraw.Draw(im)
        p0 = (c + math.cos(ang) * top_r * 0.12, cy + math.sin(ang) * top_r * 0.12)
        p1 = (c + math.cos(ang) * rim_r * 0.94, cy + math.sin(ang) * rim_r * 0.94)
        w_ = int(big * 0.045)
        dd.line([p0, p1], fill=(255, 255, 255, 255), width=w_)
        for p in (p0, p1):
            dd.ellipse([p[0] - w_ / 2, p[1] - w_ / 2, p[0] + w_ / 2, p[1] + w_ / 2], fill=(255, 255, 255, 255))
        strip.paste(downsample(im, size, size), (0, fi * size))
    return strip


def chrome(big, r, cx, cy, light=(245, 245, 248), dark=(120, 118, 124)):
    """A chrome disc as an RGBA layer."""
    layer = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    g = linear(big, big, light, dark, 60)
    layer.paste(g, (0, 0), circle_mask(big, r, cx, cy))
    return layer


def hex_points(cx, cy, r, rot=0.0):
    return [(cx + r * math.cos(math.radians(60 * k + rot)), cy + r * math.sin(math.radians(60 * k + rot))) for k in range(6)]


def toggle_strip(size, positions):
    """Mini bat toggle seen from above. positions: list of lever directions per frame: -1 left, 0 centre, 1 right."""
    big = size * SS
    c = big / 2
    base = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    sh = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(sh).polygon(hex_points(c + SS * 2, c + SS * 4, big * 0.34, 30), fill=(30, 0, 8, 110))
    base = Image.alpha_composite(base, sh.filter(ImageFilter.GaussianBlur(SS * 3)))
    d = ImageDraw.Draw(base)
    # hex nut
    nut = linear(big, big, (232, 232, 236), (122, 120, 128), 50)
    m = Image.new("L", (big, big), 0)
    ImageDraw.Draw(m).polygon(hex_points(c, c, big * 0.34, 30), fill=255)
    base.paste(nut, (0, 0), m)
    d = ImageDraw.Draw(base)
    d.polygon(hex_points(c, c, big * 0.34, 30), outline=(90, 88, 96, 255), width=SS)
    # collar
    base = Image.alpha_composite(base, chrome(big, big * 0.21, c, c, (210, 210, 216), (90, 88, 96)))
    d = ImageDraw.Draw(base)
    d.ellipse([c - big * 0.13, c - big * 0.13, c + big * 0.13, c + big * 0.13], fill=(40, 36, 44, 255))
    strip = Image.new("RGBA", (size, size * len(positions)), (0, 0, 0, 0))
    for fi, pos in enumerate(positions):
        im = base.copy()
        dd = ImageDraw.Draw(im)
        tip = (c + pos * big * 0.30, c - (0.0 if pos else 0.0))
        if pos:
            # lever: a tapered chrome rod from the collar to the tip
            for k in range(14, 0, -1):
                t = k / 14
                w_ = big * (0.075 + 0.04 * (1 - t))
                px_ = c + (tip[0] - c) * t
                col = mix((250, 250, 252), (130, 128, 136), 0.25 + 0.5 * (1 - t))
                dd.ellipse([px_ - w_, c - w_, px_ + w_, c + w_], fill=rgba(col))
            dd.ellipse([tip[0] - big * 0.10, tip[1] - big * 0.10, tip[0] + big * 0.10, tip[1] + big * 0.10], fill=(236, 236, 240, 255),
                       outline=(110, 108, 116, 255), width=SS)
            dd.ellipse([tip[0] - big * 0.05, tip[1] - big * 0.07, tip[0] + big * 0.02, tip[1] - big * 0.01], fill=(255, 255, 255, 200))
        else:
            # pointing at the viewer: just the ball tip
            im = Image.alpha_composite(im, chrome(big, big * 0.12, c, c, (255, 255, 255), (130, 128, 136)))
            dd = ImageDraw.Draw(im)
            dd.ellipse([c - big * 0.12, c - big * 0.12, c + big * 0.12, c + big * 0.12], outline=(100, 98, 106, 255), width=SS)
            dd.ellipse([c - big * 0.06, c - big * 0.08, c + big * 0.01, c - big * 0.02], fill=(255, 255, 255, 220))
        strip.paste(downsample(im, size, size), (0, fi * size))
    return strip


def stomp(size, pressed=False):
    """3PDT footswitch from above: dark hex nut, chrome ring, domed chrome cap."""
    big = size * SS
    c = big / 2
    im = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    sh = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([big * 0.04, big * 0.08, big * 0.98, big * 1.0], fill=(30, 0, 8, 140))
    im = Image.alpha_composite(im, sh.filter(ImageFilter.GaussianBlur(big * 0.03)))
    d = ImageDraw.Draw(im)
    d.ellipse([big * 0.03, big * 0.03, big * 0.97, big * 0.97], fill=(28, 26, 30, 255))
    im = Image.alpha_composite(im, chrome(big, big * 0.40, c, c, (238, 238, 242), (96, 94, 102)))
    d = ImageDraw.Draw(im)
    d.ellipse([c - big * 0.40, c - big * 0.40, c + big * 0.40, c + big * 0.40], outline=(70, 68, 76, 255), width=SS)
    capr = big * (0.27 if not pressed else 0.255)
    im = Image.alpha_composite(im, chrome(big, capr, c, c + (SS * 2 if pressed else 0), (252, 252, 254), (140, 138, 146)))
    d = ImageDraw.Draw(im)
    for k, a in enumerate((0.22, 0.16)):
        d.ellipse([c - big * a, c - big * a, c + big * a, c + big * a], outline=(150, 148, 156, 160 - 40 * k), width=SS)
    d.ellipse([c - big * 0.15, c - big * 0.20, c - big * 0.02, c - big * 0.10], fill=(255, 255, 255, 170))
    return downsample(im, size, size)


def led_strip(size, colours):
    """LED: chrome bezel and a lens per frame (None = dark)."""
    big = size * SS
    c = big / 2
    strip = Image.new("RGBA", (size, size * len(colours)), (0, 0, 0, 0))
    for fi, col in enumerate(colours):
        im = Image.new("RGBA", (big, big), (0, 0, 0, 0))
        if col:
            glow = Image.new("RGBA", (big, big), (0, 0, 0, 0))
            ImageDraw.Draw(glow).ellipse([c - big * 0.48, c - big * 0.48, c + big * 0.48, c + big * 0.48], fill=rgba(col, 150))
            im = Image.alpha_composite(im, glow.filter(ImageFilter.GaussianBlur(big * 0.10)))
        im = Image.alpha_composite(im, chrome(big, big * 0.27, c, c, (240, 240, 244), (100, 98, 106)))
        d = ImageDraw.Draw(im)
        lens = col if col else (70, 40, 60)
        d.ellipse([c - big * 0.17, c - big * 0.17, c + big * 0.17, c + big * 0.17], fill=rgba(lens))
        if col:
            d.ellipse([c - big * 0.09, c - big * 0.09, c + big * 0.09, c + big * 0.09], fill=rgba(mix(col, (255, 255, 255), 0.6)))
        d.ellipse([c - big * 0.10, c - big * 0.13, c - big * 0.01, c - big * 0.06], fill=(255, 255, 255, 150))
        strip.paste(downsample(im, size, size), (0, fi * size))
    return strip


def label_button(text, on, w, h, rotated, colours, size=17):
    """A printed legend that lights up when its position is selected (touch to select)."""
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    fg, hi_bg = colours
    fnt = font(FONT_SEMI, size)
    if on:
        d = ImageDraw.Draw(im)
        d.rounded_rectangle([1, 1, w - 2, h - 2], radius=min(w, h) // 2 - 1, fill=rgba(hi_bg, 235))
        col = (255, 255, 255, 255)
    else:
        col = rgba(fg, 255)
    if rotated:
        t = rotated_text(text, fnt, col, track=1.6)
        im.alpha_composite(t, ((w - t.width) // 2, (h - t.height) // 2))
    else:
        d = ImageDraw.Draw(im)
        tracked(d, (w / 2, h / 2), text, fnt, col, track=1.2)
    return im


def round_button(size, label, on, colour, ring=(205, 160, 202), off_fill=(40, 20, 46), off_text=None):
    """Hidden-panel hold buttons (FREEZE, OVERDUB) and the MIDI page buttons."""
    big = size * SS
    c = big / 2
    im = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    if on:
        glow = Image.new("RGBA", (big, big), (0, 0, 0, 0))
        ImageDraw.Draw(glow).ellipse([big * 0.02, big * 0.02, big * 0.98, big * 0.98], fill=rgba(colour, 150))
        im = Image.alpha_composite(im, glow.filter(ImageFilter.GaussianBlur(big * 0.06)))
    d = ImageDraw.Draw(im)
    d.ellipse([big * 0.08, big * 0.08, big * 0.92, big * 0.92], fill=rgba(colour) if on else rgba(off_fill),
              outline=rgba(ring), width=int(SS * 2.5))
    fnt = font(FONT_SEMI, int(big * 0.17))
    tracked(d, (c, c), label, fnt, (40, 14, 44, 255) if on else rgba(off_text or ring), track=SS)
    return downsample(im, size, size)


def pill_button(text, on, w, h, colour):
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    d.rounded_rectangle([SS, SS, w * SS - SS, h * SS - SS], radius=h * SS / 2 - SS,
                        fill=rgba(colour) if on else (255, 255, 255, 60), outline=rgba(colour), width=int(SS * 2))
    tracked(d, (w * SS / 2, h * SS / 2), text, font(FONT_SEMI, int(h * SS * 0.46)),
            (255, 255, 255, 255) if on else rgba(colour), track=SS * 1.2)
    return downsample(big, w, h)


def dip_switch(on, w, h):
    """One slot of a red dip switch bank: a dark recess with a white slider (ON = slider down, as on the pedal)."""
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    bw, bh = w * SS, h * SS
    d.rounded_rectangle([0, 0, bw - 1, bh - 1], radius=SS * 4, fill=rgba(DIP_RED_LO))
    d.rounded_rectangle([SS * 2, SS * 2, bw - SS * 2, bh - SS * 2], radius=SS * 3, fill=(110, 18, 20, 255))
    sh = int(bh * 0.46)
    y0 = bh - SS * 3 - sh if on else SS * 3
    d.rounded_rectangle([SS * 4, y0 + SS * 2, bw - SS * 4, y0 + sh + SS * 2], radius=SS * 3, fill=(60, 8, 10, 160))
    d.rounded_rectangle([SS * 4, y0, bw - SS * 4, y0 + sh], radius=SS * 3, fill=(248, 246, 244, 255))
    for k in range(3):
        yy = y0 + sh * (0.35 + 0.15 * k)
        d.line([(SS * 8, yy), (bw - SS * 8, yy)], fill=(200, 196, 196, 255), width=SS)
    return downsample(big, w, h)


# ------------------------------------------------------------------------------------------------------------------
# Small vector icons (wet = drop, loop = ring)
# ------------------------------------------------------------------------------------------------------------------
def draw_drop(d, cx, cy, s, fill):
    d.ellipse([cx - s * 0.5, cy - s * 0.1, cx + s * 0.5, cy + s * 0.9], fill=fill)
    d.polygon([(cx - s * 0.47, cy + s * 0.32), (cx, cy - s * 0.75), (cx + s * 0.47, cy + s * 0.32)], fill=fill)


def draw_ring(d, cx, cy, s, fill, width=3):
    d.arc([cx - s * 0.55, cy - s * 0.55, cx + s * 0.55, cy + s * 0.55], 300, 230, fill=fill, width=width)


def draw_wave(d, kind, x, y, w, h, fill, width=3):
    pts = []
    import random
    rnd = random.Random(3)
    lv = [rnd.random() for _ in range(6)]
    for i in range(41):
        t = i / 40
        if kind == 0:
            v = 1 - abs(2 * ((2 * t) % 1) - 1)
        elif kind == 1:
            v = 1.0 if (2 * t) % 1 < 0.5 else 0.0
        elif kind == 2:
            v = 0.5 - 0.5 * math.cos(4 * math.pi * t)
        elif kind == 3:
            v = lv[min(5, int(t * 6))]
        else:
            k = min(4, int(t * 5)); f = t * 5 - k
            v = lv[k] + (lv[k + 1] - lv[k]) * (0.5 - 0.5 * math.cos(math.pi * f))
        pts.append((x + w * t, y + h * (1 - v)))
    if kind in (1, 3):
        stp = []
        for i, p in enumerate(pts):
            if i:
                stp.append((p[0], pts[i - 1][1]))
            stp.append(p)
        pts = stp
    d.line(pts, fill=fill, width=width, joint="curve")


# ------------------------------------------------------------------------------------------------------------------
# Backgrounds
# ------------------------------------------------------------------------------------------------------------------
def enclosure(im, x0, y0, w, h, top, bot, outline, radius=30):
    """Rounded enclosure with a soft drop shadow and an edge highlight."""
    sh = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([x0 + 3, y0 + 6, x0 + w + 3, y0 + h + 6], radius=radius, fill=(0, 0, 0, 120))
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(7)))
    body = linear(w, h, top, bot, 90).convert("RGBA")
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w - 1, h - 1], radius=radius, fill=255)
    im.paste(body, (x0, y0), m)
    d = ImageDraw.Draw(im, "RGBA")
    d.rounded_rectangle([x0, y0, x0 + w - 1, y0 + h - 1], radius=radius, outline=rgba(outline, 200), width=2)
    d.rounded_rectangle([x0 + 3, y0 + 3, x0 + w - 4, y0 + h - 4], radius=radius - 3, outline=(255, 255, 255, 40), width=1)
    return m


def sun_layer(w, h, cx, cy, r, alpha=255, bands=7):
    """The pedal's sun: a peach-to-orange disc cut by horizontal bands that grow toward the bottom (RGBA, w x h,
    drawn at 2x and reduced)."""
    big = Image.new("RGBA", (w * 2, h * 2), (0, 0, 0, 0))
    cx, cy, r = cx * 2, cy * 2, r * 2
    grad = linear(w * 2, h * 2, SUN_HI, SUN_LO, 90).convert("RGBA")
    m = Image.new("L", big.size, 0)
    dm = ImageDraw.Draw(m)
    dm.ellipse([cx - r, cy - r, cx + r, cy + r], fill=alpha)
    # horizontal cuts in the lower half, each wider than the last (a retro sunset)
    y = cy - r * 0.10
    gap = 5.0
    for k in range(bands):
        dm.rectangle([cx - r - 2, y, cx + r + 2, y + gap], fill=0)
        y += gap + r * 0.13 * (1.0 - k / (bands + 1))
        gap *= 1.55
    big.paste(grad, (0, 0), m)
    # a faint stripe texture in the upper half (the half-tone look of the print)
    st = Image.new("RGBA", big.size, (0, 0, 0, 0))
    sd = ImageDraw.Draw(st)
    for k in range(0, int(r * 0.9), 14):
        yy = cy - r + k
        sd.line([(cx - r, yy), (cx + r, yy)], fill=rgba(SUN_STRIPE, 70), width=4)
    st.putalpha(ImageChops.multiply(st.getchannel("A"), m))
    big = Image.alpha_composite(big, st)
    return downsample(big, w, h)


def lettering(text, size, fill, shadow, track=6):
    """Big chunky lettering with a hard offset shadow, as an RGBA image."""
    fnt = font(FONT_SEMI, size)
    tmp = ImageDraw.Draw(Image.new("RGBA", (4, 4)))
    widths = [tmp.textlength(ch, font=fnt) for ch in text]
    tw = int(sum(widths) + track * (len(text) - 1)) + 20
    asc, desc = fnt.getmetrics()
    im = Image.new("RGBA", (tw, asc + desc + 16), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for dx, dy, col in ((4, 4, shadow), (0, 0, fill)):
        x = 8 + dx
        for ch, w_ in zip(text, widths):
            d.text((x, 4 + dy), ch, font=fnt, fill=col, stroke_width=1, stroke_fill=col)
            x += w_ + track
    return im


def draw_face(im):
    x0, y0, w, h = FACE_X, 6, PANEL_W, HT - 12
    m = enclosure(im, x0, y0, w, h, BODY_HI, BODY_LO, PRINT_DARK)
    art = sun_layer(w, h, w // 2, h + 70, 300)
    im.paste(art, (x0, y0), ImageChops.multiply(art.getchannel("A"), m))
    d = ImageDraw.Draw(im, "RGBA")
    # the red dip switch banks peeking over the top edge
    for xx in (x0 + 200, x0 + 312):
        d.rounded_rectangle([xx, y0 - 4, xx + 100, y0 + 4], radius=3, fill=rgba(DIP_RED_LO))
    # knob boxes on the two channel strips
    for col in (0, 2):
        cx = cx_of(FACE_X, col)
        d.rounded_rectangle([cx - 90, 14, cx + 90, 324], radius=26, outline=rgba(PRINT_SOFT, 200), width=3)
    lab = font(FONT_SEMI, 22)
    ny1 = K1Y + KNOB // 2 + NAME_DY
    ny2 = K2Y + KNOB // 2 + NAME_DY
    for col, (n1, n2) in enumerate((("TIME", "MODIFY"), ("MIX (RAMP)", None), ("LENGTH", "MODIFY"))):
        cx = cx_of(FACE_X, col)
        tracked(d, (cx, ny1), n1, lab, rgba(PRINT), track=2)
        if n2:
            tracked(d, (cx, ny2), n2, lab, rgba(PRINT), track=2)
    tracked(d, (cx_of(FACE_X, 1), K2Y + CLOCK_KNOB // 2 + CLOCK_NAME_DY), "CLOCK", lab, rgba(PRINT), track=2)
    draw_drop(d, cx_of(FACE_X, 0) - 54, ny2 - 2, 13, rgba(PRINT))
    draw_ring(d, cx_of(FACE_X, 2) - 60, ny2, 16, rgba(PRINT), 3)
    # clock scale: each name at the centre of its step's range on the knob (stepped clock)
    cx, cy = cx_of(FACE_X, 1), K2Y
    sf = font(FONT_SEMI, 15)
    centres = (2, 10, 22, 34.5, 47, 61.5, 76.5, 89.5, 102.5, 115.5, 124.5)
    for name, v in zip(("2k", "3k", "4k", "6k", "8k", "12k", "16k", "24k", "32k", "48k", "64k"), centres):
        ang = math.radians(-90 - 150 + 300 * v / 127)
        tracked(d, (cx + math.cos(ang) * 70, cy + math.sin(ang) * 60), name, sf, rgba(PRINT), track=0.5)
        d.line([(cx + math.cos(ang) * 46, cy + math.sin(ang) * 46), (cx + math.cos(ang) * 51, cy + math.sin(ang) * 51)],
               fill=rgba(PRINT), width=2)
    # DOWNBAD across the sun, white with a dark red shadow
    let = lettering("DOWNBAD", 74, rgba(LETTER), rgba(PRINT_DARK, 200), track=7)
    im.alpha_composite(let, (cx_of(FACE_X, 1) - let.width // 2, LET_Y - let.height // 2))
    d = ImageDraw.Draw(im, "RGBA")
    tracked(d, (cx_of(FACE_X, 1), HT - 22), "PRESET", font(FONT_SEMI, 13), rgba(LETTER), track=2.5)
    draw_drop(d, cx_of(FACE_X, 0) - 64, FS_Y + 26, 12, rgba(LETTER))
    draw_ring(d, cx_of(FACE_X, 2) + 66, FS_Y + 26, 16, rgba(LETTER), 3)


def draw_glue_drop(d, cx, cy, s, fill):
    """A drip of glue (the GLUE knob's mark)."""
    d.ellipse([cx - s * 0.45, cy, cx + s * 0.45, cy + s * 0.9], fill=fill)
    d.polygon([(cx - s * 0.42, cy + s * 0.35), (cx, cy - s * 0.55), (cx + s * 0.42, cy + s * 0.35)], fill=fill)
    d.rectangle([cx - s * 0.7, cy - s * 0.85, cx + s * 0.7, cy - s * 0.6], fill=fill)


def draw_hidden(im, active):
    x0, y0, w, h = HID_X, 6, PANEL_W, HT - 12
    m = enclosure(im, x0, y0, w, h, INK_TOP, INK_BOT, (20, 20, 22))
    sun = sun_layer(w, h, w // 2, h + 110, 230, alpha=150, bands=6)
    im.paste(sun, (x0, y0), ImageChops.multiply(sun.getchannel("A"), m))
    d = ImageDraw.Draw(im, "RGBA")
    title = rotated_text("HIDDEN OPTIONS", font(FONT_SEMI, 19), rgba(HID_ACCENT if active else HID_LINE), track=4)
    im.alpha_composite(title, ((FACE_X + PANEL_W + HID_X) // 2 - title.width // 2, HT // 2 - title.height // 2))
    d = ImageDraw.Draw(im, "RGBA")
    for col in (1, 2):
        xx = HID_X + STRIP * col
        for yy in range(24, 440, 9):
            d.ellipse([xx - 1, yy, xx + 1, yy + 2], fill=rgba(HID_LINE, 70))
    lab = font(FONT_SEMI, 19)
    names = (("CROSS", "EQ", "SYNC"), ("BALANCE", "GLUE", "SPREAD SOLO"), ("FADE", "BLEND", "CROSS INPUT"))
    ny1 = K1Y + KNOB // 2 + NAME_DY
    ny2 = K2Y + KNOB // 2 + NAME_DY
    for col in range(3):
        cx = cx_of(HID_X, col)
        tracked(d, (cx, ny1), names[col][0], lab, rgba(HID_TEXT), track=1.5)
        tracked(d, (cx, ny2), names[col][1], lab, rgba(HID_TEXT), track=1.5)
        tracked(d, (cx, TOG_Y - 44), names[col][2], font(FONT_SEMI, 16), rgba(HID_LINE), track=2)
    tiny = font(FONT_MED, 12)
    acc = rgba(HID_ACCENT)
    c0, c1, c2 = cx_of(HID_X, 0), cx_of(HID_X, 1), cx_of(HID_X, 2)
    # cross: two arrows crossing (one channel moves the other: amplitude and pitch)
    for sgn in (-1, 1):
        d.line([(c0 - 72, K1Y + 10 * sgn), (c0 - 56, K1Y - 10 * sgn)], fill=rgba(HID_LINE), width=2)
    tracked(d, (c0 + 64, K1Y - 30), "AMP", tiny, rgba(HID_LINE), track=1.5)
    tracked(d, (c0 + 64, K1Y - 16), "+ PITCH", tiny, rgba(HID_LINE), track=1.5)
    # eq: dark / flat / thin
    tracked(d, (c0 - 62, K2Y + 38), "DARK", tiny, rgba(HID_LINE), track=1.5)
    tracked(d, (c0, K2Y - 54), "FLAT", tiny, acc, track=1.5)
    tracked(d, (c0 + 62, K2Y + 38), "THIN", tiny, rgba(HID_LINE), track=1.5)
    # balance: wet left, loop right, even at noon
    tracked(d, (c1, K1Y - 54), "EVEN", tiny, acc, track=1.5)
    draw_drop(d, c1 - 60, K1Y + 30, 10, rgba(HID_LINE))
    draw_ring(d, c1 + 60, K1Y + 32, 13, rgba(HID_LINE), 2)
    # glue: from a little warmth to destroyed
    draw_glue_drop(d, c1 - 62, K2Y + 28, 10, rgba(HID_LINE))
    tracked(d, (c1 + 62, K2Y + 38), "DESTROY", tiny, acc, track=1.2)
    # fade: dots shrinking from "no fade" (max) to a quick fade
    for k in range(6):
        ang = math.radians(-90 - 150 + 300 * k / 5)
        rr = 2.5 + k * 0.7
        d.ellipse([c2 + math.cos(ang) * 58 - rr, K1Y + math.sin(ang) * 56 - rr,
                   c2 + math.cos(ang) * 58 + rr, K1Y + math.sin(ang) * 56 + rr], fill=rgba(HID_LINE, 90 + 30 * k))
    tracked(d, (c2 + 66, K1Y + 36), "NO FADE", tiny, rgba(HID_LINE), track=1)
    tracked(d, (c2 - 60, K2Y + 40), "NONE", tiny, rgba(HID_LINE), track=1)
    tracked(d, (c2 + 58, K2Y + 40), "FULL", tiny, rgba(HID_LINE), track=1)
    # bottom row: the footswitch hold functions, effect volume and ramp speed
    for col, txt in ((0, "WET HOLD"), (2, "LOOP HOLD")):
        tracked(d, (cx_of(HID_X, col), HID_BTN_Y - 56), txt, tiny, rgba(HID_LINE, 190), track=2)
    sm = font(FONT_SEMI, 14)
    tracked(d, (c1 - 47, SMALL_Y - SMALL // 2 - 12), "VOLUME", sm, rgba(HID_TEXT), track=1.5)
    tracked(d, (c1 + 47, SMALL_Y - SMALL // 2 - 12), "RAMP SPEED", sm, rgba(HID_TEXT), track=1.0)
    tracked(d, (c1, HT - 14), "VOLUME = HOLD LOOP + MIX", tiny, rgba(HID_LINE, 190), track=1.2)


def draw_pedal_tab(active_hidden):
    im = Image.new("RGBA", (W, HT), BG_BOT + (255,))
    im.alpha_composite(linear(W, HT, BG_TOP, BG_BOT, 90).convert("RGBA"))
    draw_face(im)
    draw_hidden(im, active_hidden)
    return im


# --- DIPS ---------------------------------------------------------------------------------------------------------
DIP_W, DIP_H, DIP_PITCH = 50, 104, 60
DIP_Y = 250
# the pedal's top edge: left block CONTROL (ramping / expression targets), right block CUSTOMIZE, switches 1..8
DIP_BANKS = [
    ("CONTROL", ["Ramp Time", "Ramp Mod W", "Ramp Clock", "Ramp Mod L", "Ramp Length", "Bounce", "Sweep", "Polarity"],
     ["TIME", "MODIFY", "CLOCK", "MODIFY", "LENGTH", "BOUNCE", "SWEEP", "POLARITY"]),
    ("CUSTOMIZE", ["Miso", "Spread", "Dry Kill", "Trails", "Latch", "Half", "Smooth", "Dry Glue"],
     ["MISO", "SPREAD", "DRY KILL", "TRAILS", "LATCH", "HALF", "SMOOTH", "DRY GLUE"]),
]
BLOCK_W = 8 * DIP_PITCH + 22
BLOCK_X = [(W - 2 * BLOCK_W - 56) // 2, (W - 2 * BLOCK_W - 56) // 2 + BLOCK_W + 56]


def dip_x(bank, k):
    return BLOCK_X[bank] + 11 + k * DIP_PITCH + (DIP_PITCH - DIP_W) // 2


DIP_NOTES = [
    ("TIME ... LENGTH", "Knobs that ramp / follow expression (MIX becomes RAMP SPEED)"),
    ("BOUNCE", "On: continuous motion. Off: one ramp when the pedal turns on"),
    ("SWEEP", "B: knob sets the top of the range.  T: knob sets the bottom"),
    ("POLARITY", "Expression direction (F forward, R reverse)"),
    ("MISO", "Mono in, stereo out"),
    ("SPREAD", "Stereo per mode: wide spectra, ping-pong repeats, panned notes"),
    ("DRY KILL", "No dry signal, even when bypassed"),
    ("TRAILS", "Wet effects ring out after bypass"),
    ("LATCH", "Hold functions latch (FREEZE / OVERDUB here always latch)"),
    ("HALF", "Half the loop buffer (the original MOOD's loop length)"),
    ("SMOOTH", "CLOCK sweeps smoothly instead of in harmonised steps"),
    ("DRY GLUE", "GLUE on the dry signal too: MIX at 0 = a stereo saturator"),
]


def draw_dips_tab():
    im = Image.new("RGBA", (W, HT), (0, 0, 0, 255))
    im.alpha_composite(linear(W, HT, mix(SIDE, (0, 0, 0), 0.05), mix(SIDE, (0, 0, 0), 0.55), 90).convert("RGBA"))
    sun = sun_layer(W, HT, W // 2, HT + 300, 420, alpha=60, bands=8)
    im.alpha_composite(sun)
    d = ImageDraw.Draw(im, "RGBA")
    tracked(d, (W / 2, 28), "DIP SWITCHES", font(FONT_SEMI, 24), (255, 240, 236, 255), track=4)
    tracked(d, (W / 2, 52), "THE PEDAL'S TOP EDGE  -  SAVED WITH EACH PRESET", font(FONT_MED, 14), (255, 226, 220, 190), track=2)
    lab = font(FONT_SEMI, 17)
    for b, (bank, _, legends) in enumerate(DIP_BANKS):
        bx = BLOCK_X[b]
        sh = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ImageDraw.Draw(sh).rounded_rectangle([bx + 4, DIP_Y - 18 + 8, bx + BLOCK_W + 4, DIP_Y + DIP_H + 40 + 8], radius=8, fill=(30, 0, 0, 150))
        im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(6)))
        body = linear(BLOCK_W, DIP_H + 58, DIP_RED_HI, DIP_RED, 90).convert("RGBA")
        m = Image.new("L", body.size, 0)
        ImageDraw.Draw(m).rounded_rectangle([0, 0, body.size[0] - 1, body.size[1] - 1], radius=8, fill=255)
        im.paste(body, (bx, DIP_Y - 18), m)
        d = ImageDraw.Draw(im, "RGBA")
        d.rounded_rectangle([bx, DIP_Y - 18, bx + BLOCK_W - 1, DIP_Y + DIP_H + 39], radius=8, outline=rgba(DIP_RED_LO), width=2)
        for k in range(8):
            x = dip_x(b, k)
            tracked(d, (x + DIP_W / 2, DIP_Y - 8), str(k + 1), font(FONT_SEMI, 14), (255, 225, 220, 230), track=0)
            col = SUN_HI if legends[k] in ("DRY GLUE", "HALF") else (255, 246, 244)
            t = rotated_text(legends[k], lab, rgba(col), track=1.4)
            im.alpha_composite(t, (int(x + DIP_W / 2 - t.width / 2), DIP_Y - 26 - t.height))
            if bank == "CONTROL" and legends[k] == "MODIFY":
                icon_y = DIP_Y - 30 - t.height - 14
                if k == 1:
                    draw_drop(d, x + DIP_W / 2, icon_y, 11, (255, 246, 244, 255))
                else:
                    draw_ring(d, x + DIP_W / 2, icon_y, 14, (255, 246, 244, 255), 2)
        tracked(d, (bx + BLOCK_W / 2, DIP_Y + DIP_H + 22), "ON", font(FONT_SEMI, 13), (255, 225, 220, 220), track=3)
        d.text((bx - 40, DIP_Y + 4), "OFF", font=font(FONT_SEMI, 15), fill=(255, 240, 236, 255))
        d.text((bx - 34, DIP_Y + DIP_H - 22), "ON", font=font(FONT_SEMI, 15), fill=(255, 240, 236, 255))
        yy = DIP_Y + DIP_H + 58
        d.line([(bx + 10, yy), (bx + BLOCK_W - 10, yy)], fill=(255, 240, 236, 200), width=2)
        tracked(d, (bx + BLOCK_W / 2, yy + 18), bank, font(FONT_SEMI, 18), (255, 240, 236, 255), track=4)
        if bank == "CONTROL":
            for k, txt in ((6, "B / T"), (7, "F / R")):
                tracked(d, (dip_x(b, k) + DIP_W / 2, DIP_Y + DIP_H + 44), txt, font(FONT_SEMI, 12), (255, 225, 220, 255), track=1)
    nf, bf = font(FONT_MED, 15), font(FONT_SEMI, 15)
    y0 = DIP_Y + DIP_H + 104
    for i, (k, txt) in enumerate(DIP_NOTES):
        col, row = i // 6, i % 6
        x = 40 + col * 624
        y = y0 + row * 21
        d.text((x, y), k, font=bf, fill=(255, 240, 236, 255))
        d.text((x + 118, y), txt, font=nf, fill=(255, 232, 228, 220))
    return im


# --- MIDI ---------------------------------------------------------------------------------------------------------
MIDI_ROW_Y = 150                          # knob centres
MIDI_X = [116, 290, 464, 638]
MIDI_KNOB = 84
MIDI_CH = (676, 520)                      # small MIDI channel knob (touch only)
# 0.2.0: Soup STEP RATE (Q-Link row 2) sits where the IGNORE / FOLLOW pair was; MIDI CLOCK is now one FOLLOW button
STEP = (88, 350)                          # small knob centre
COL_R = 204                               # right half of the left block: MIDI CLOCK and EXPRESSION buttons
CC_ROWS = [("14", "TIME"), ("15", "MIX"), ("16", "LENGTH"), ("17", "MODIFY wet"), ("18", "CLOCK"), ("19", "MODIFY loop"),
           ("20", "RAMP SPEED"), ("21", "WET MODE 0/2/3+"), ("22", "ROUTING 0/2/3+"), ("23", "LOOP MODE 0/2/3+"),
           ("24", "CROSS"), ("25", "BALANCE"), ("26", "FADE"), ("27", "EQ"), ("28", "GLUE"), ("29", "BLEND"),
           ("30", "VOLUME"), ("31", "SYNC 0/2/3+"), ("32", "SPREAD 0/2/3+"), ("33", "CROSS INPUT 0/2/3+"),
           ("51", "MIDI CLOCK"), ("52", "RAMPING"), ("53", "CLK DIV wet 0-7"), ("54", "CLK DIV loop 0-7"),
           ("61-68", "CONTROL dips"), ("71-78", "CUSTOMIZE dips"), ("85", "EQ TARGET 0/2/3+"), ("93", "TAP"),
           ("100", "EXPRESSION"), ("102", "LOOP footswitch"), ("103", "WET footswitch"), ("105", "FREEZE"),
           ("106", "OVERDUB"), ("PC", "1 = R, 2 = L slot")]


def draw_midi_tab():
    im = Image.new("RGBA", (W, HT), BG_BOT + (255,))
    im.alpha_composite(linear(W, HT, BG_TOP, BG_BOT, 90).convert("RGBA"))
    m = enclosure(im, 10, 6, 740, HT - 12, BODY_HI, BODY_LO, PRINT_DARK)
    sun = sun_layer(740, HT - 12, 610, HT + 40, 190, alpha=210, bands=6)
    im.paste(sun, (10, 6), ImageChops.multiply(sun.getchannel("A"), m))
    enclosure(im, 768, 6, 502, HT - 12, INK_TOP, INK_BOT, (20, 20, 22))
    d = ImageDraw.Draw(im, "RGBA")
    tracked(d, (380, 30), "MIDI  &  SYNC", font(FONT_SEMI, 22), rgba(PRINT), track=4)
    lab = font(FONT_SEMI, 18)
    for x, n in zip(MIDI_X, ("VOLUME", "CLK DIV", "CLK DIV", "EXPRESSION")):
        tracked(d, (x, MIDI_ROW_Y + 54), n, lab, rgba(PRINT), track=1.5)
    draw_drop(d, MIDI_X[1] + 46, MIDI_ROW_Y + 53, 10, rgba(PRINT))
    draw_ring(d, MIDI_X[2] + 46, MIDI_ROW_Y + 54, 13, rgba(PRINT), 2)
    d.rounded_rectangle([24, 92, 736, 264], radius=22, outline=rgba(PRINT_SOFT, 200), width=2)
    cap = font(FONT_SEMI, 16)
    for (x, y, t) in ((STEP[0], 298, "STEP RATE"), (COL_R, 300, "MIDI CLOCK"), (COL_R, 380, "EXPRESSION"), (150, 460, "RAMPING"),
                      (420, 300, "TAP TEMPO"), (420, 452, "SAVE PRESET SLOT"), (676, 300, "EQ TARGET"),
                      (676, 466, "MIDI CH")):
        tracked(d, (x, y), t, cap, rgba(PRINT), track=2)
    tiny = font(FONT_MED, 13)
    notes = ["Step Rate: how fast Soup steps (Auto = wet MODIFY sets it; with Follow, a note value).",
             "Follow: Relay TIME and the loop length lock to the MPC tempo, using CLK DIV as the beat.",
             "Stop freezes the ramp where it is.  Exp On: EXPRESSION moves the CONTROL-dip knobs.",
             "Save stores what you hear in the preset toggle's L or R slot (the toggle recalls it)."]
    for i, t in enumerate(notes):
        d.text((26, 537 + i * 19), t, font=tiny, fill=rgba(PRINT))
    # CC chart
    tracked(d, (1019, 30), "PEDAL  CC MAP", font(FONT_SEMI, 20), rgba(HID_TEXT), track=3)
    tracked(d, (1019, 50), "MIDI CH 2 BY DEFAULT  -  VALUE = PLUGIN VALUE", font(FONT_MED, 12), rgba(HID_LINE, 220), track=1.5)
    cf, nf = font(FONT_SEMI, 14), font(FONT_MED, 14)
    for i, (c, n) in enumerate(CC_ROWS):
        col, row = i // 17, i % 17
        x = 786 + col * 244
        y = 68 + row * 32
        d.rounded_rectangle([x, y, x + 50, y + 23], radius=6, fill=rgba(HID_ACCENT, 60))
        tracked(d, (x + 25, y + 11.5), c, cf, rgba(HID_TEXT), track=0.5)
        d.text((x + 58, y + 3), n, font=nf, fill=rgba(HID_TEXT, 230))
    return im


# ------------------------------------------------------------------------------------------------------------------
# Layout table: every live control, shared by TUI.json and the previews
# ------------------------------------------------------------------------------------------------------------------
TOG = 66        # toggle image size
LEGEND_ROT = (26, 92)


def face_widgets():
    """PEDAL / HIDDEN tabs (same screen)."""
    wg = []
    face_knobs = (("Time", "Modify Wet"), ("Mix", "Clock"), ("Length", "Modify Loop"))
    hid_knobs = (("Cross", "EQ"), ("Balance", "Glue"), ("Fade", "Blend"))
    for col in range(3):
        for r, ky in enumerate((K1Y, K2Y)):
            clock = face_knobs[col][r] == "Clock"
            wg.append(dict(kind="knob", param=face_knobs[col][r], cx=cx_of(FACE_X, col), cy=ky,
                           size=CLOCK_KNOB if clock else KNOB, strip="knob_clock.png" if clock else "knob_face.png",
                           pill=CLOCK_PILL_DY if clock else PILL_DY, vcol=PRINT))
            wg.append(dict(kind="knob", param=hid_knobs[col][r], cx=cx_of(HID_X, col), cy=ky, size=KNOB, strip="knob_face.png",
                           pill=PILL_DY, vcol=HID_TEXT))
    # face toggles with printed legends (touch a legend to select it; drag the lever too)
    wet_cx, loop_cx, mid_cx = cx_of(FACE_X, 0), cx_of(FACE_X, 2), cx_of(FACE_X, 1)
    wg.append(dict(kind="lever", param="Wet Mode", cx=wet_cx - 34, cy=TOG_Y, strip="tog3_lcr.png", frames=3))
    for k, t in enumerate(("SOUP", "RELAY", "FLIP")):
        wg.append(dict(kind="legend", param="Wet Mode", idx=k, n=3, x=wet_cx + 4 + k * 28, y=TOG_Y - 46, w=LEGEND_ROT[0], h=LEGEND_ROT[1],
                       img="lg_wet_%d" % k, text=t, rotated=True, fg=PRINT, hi=PRINT_DARK))
    wg.append(dict(kind="lever", param="Loop Mode", cx=loop_cx - 34, cy=TOG_Y, strip="tog3_rcl.png", frames=3))
    for k, t in enumerate(("MASK", "RADIO", "BURST")):
        idx = 2 - k
        wg.append(dict(kind="legend", param="Loop Mode", idx=idx, n=3, x=loop_cx + 4 + k * 28, y=TOG_Y - 46, w=LEGEND_ROT[0], h=LEGEND_ROT[1],
                       img="lg_loop_%d" % idx, text=t, rotated=True, fg=PRINT, hi=PRINT_DARK))
    wg.append(dict(kind="lever", param="Routing", cx=mid_cx, cy=TOG_Y, strip="tog3_lcr.png", frames=3))
    for k, t in enumerate(("IN", "IN+LOOP", "LOOP")):
        wg.append(dict(kind="legend", param="Routing", idx=k, n=3, x=mid_cx - 96 + k * 64, y=TOG_Y + 36, w=64, h=26,
                       img="lg_route_%d" % k, text=t, rotated=False, fg=PRINT, hi=PRINT_DARK, size=15))
    # preset toggle (small) with L / LIVE / R
    wg.append(dict(kind="lever", param="Preset", cx=mid_cx, cy=FS_Y - 8, strip="tog3_small.png", frames=3, size=52))
    for k, t in enumerate(("L", "LIVE", "R")):
        wg.append(dict(kind="legend", param="Preset", idx=k, n=3, x=mid_cx - 28 + (k - 1) * 66, y=FS_Y - 8 - (12 if k != 1 else 56),
                       w=56, h=24, img="lg_preset_%d" % k, text=t, rotated=False, fg=LETTER, hi=PRINT_DARK, size=14))
    # footswitches + LEDs (drawn from the footswitch parameters; the freeze / overdub colour shows while both are on)
    for col, p, hold, strip, over in ((0, "Wet On", "Freeze", "led_wet.png", "led_freeze.png"),
                                      (2, "Loop On", "Overdub", "led_loop.png", "led_dub.png")):
        cx = cx_of(FACE_X, col)
        wg.append(dict(kind="led", param=p, cx=cx, cy=LED_Y, size=34, strip=strip, frames=2))
        wg.append(dict(kind="ledover", param=hold, also=p, cx=cx, cy=LED_Y, size=34, img=over))
        wg.append(dict(kind="stomp", param=p, cx=cx, cy=FS_Y, size=FS))
    # hidden toggles
    hid_tog = (("Sync", ("LOOP>WET", "OFF", "WET>LOOP")), ("Spread Solo", ("WET", "BOTH", "LOOP")),
               ("Cross Input", ("WET>LOOP", "INPUT", "LOOP>WET")))
    for col, (p, legends) in enumerate(hid_tog):
        cx = cx_of(HID_X, col)
        n = len(legends)
        wg.append(dict(kind="lever", param=p, cx=cx, cy=TOG_Y, strip="tog3_lcr.png", frames=n))
        lw = 62
        for k, t in enumerate(legends):
            x = cx - lw * n / 2 + k * lw
            wg.append(dict(kind="legend", param=p, idx=k, n=n, x=int(x), y=TOG_Y + 40, w=lw, h=24, img="lg_h%d_%d" % (col, k),
                           text=t, rotated=False, fg=HID_LINE, hi=(196, 88, 40), size=11 if len(t) > 5 else 13))
    # hold buttons, effect volume and ramp speed
    wg.append(dict(kind="button", param="Freeze", cx=cx_of(HID_X, 0), cy=HID_BTN_Y, size=86, on="btn_freeze_on.png", off="btn_freeze_off.png"))
    wg.append(dict(kind="button", param="Overdub", cx=cx_of(HID_X, 2), cy=HID_BTN_Y, size=86, on="btn_dub_on.png", off="btn_dub_off.png"))
    for dx, p in ((-47, "Volume"), (47, "Ramp Speed")):
        wg.append(dict(kind="knob", param=p, cx=cx_of(HID_X, 1) + dx, cy=SMALL_Y, size=SMALL, strip="knob_small.png",
                       pill=14, vcol=HID_TEXT, cellw=90))
    return wg


def dips_widgets():
    wg = []
    for b, (_, params, _) in enumerate(DIP_BANKS):
        for k, p in enumerate(params):
            wg.append(dict(kind="dip", param=p, x=dip_x(b, k), y=DIP_Y, w=DIP_W, h=DIP_H))
    return wg


def midi_widgets():
    wg = []
    for x, p in zip(MIDI_X, ("Volume", "Clk Div Wet", "Clk Div Loop", "Expression")):
        wg.append(dict(kind="knob", param=p, cx=x, cy=MIDI_ROW_Y, size=MIDI_KNOB, strip="knob_mid.png", pill=PILL_DY + 14, vcol=PRINT))
    wg.append(dict(kind="knob", param="Step Rate", cx=STEP[0], cy=STEP[1], size=SMALL, strip="knob_small.png", pill=14, vcol=PRINT,
                   cellw=100))
    wg.append(dict(kind="pill", param="MIDI Clock", idx=1, n=1, x=COL_R - 52, y=322, w=104, h=40, img="pill_follow", text="FOLLOW"))
    wg.append(dict(kind="pill", param="Exp Active", idx=1, n=1, x=COL_R - 52, y=402, w=104, h=40, img="pill_exp", text="EXP ON"))
    for k, t in enumerate(("STOP", "RUN")):
        wg.append(dict(kind="pill", param="Ramping", idx=k, n=2, x=40 + k * 112, y=482, w=104, h=40, img="pill_ramping_%d" % k, text=t))
    wg.append(dict(kind="button", param="Tap", cx=420, cy=376, size=110, on="btn_tap_on.png", off="btn_tap_off.png"))
    wg.append(dict(kind="pill", param="Save Left", idx=1, n=1, x=318, y=474, w=96, h=44, img="pill_savel", text="SAVE L"))
    wg.append(dict(kind="pill", param="Save Right", idx=1, n=1, x=424, y=474, w=96, h=44, img="pill_saver", text="SAVE R"))
    for k, t in enumerate(("WET", "BOTH", "LOOP")):
        wg.append(dict(kind="pill", param="EQ Target", idx=k, n=3, x=624, y=322 + k * 44, w=104, h=38, img="pill_eqt_%d" % k, text=t))
    wg.append(dict(kind="knob", param="MIDI Ch", cx=MIDI_CH[0], cy=MIDI_CH[1], size=SMALL, strip="knob_small.png", pill=14, vcol=PRINT,
                   cellw=100))
    return wg


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
FONT_NAME = "Titillium Web"


def label(kind, colour, height, just="horizontallyCentred verticallyCentred", style="SemiBold", text=None, handle="Data"):
    pairs = [("version", 1),
             ("textStyle", obj(("version", 1),
                               ("font", obj(("version", 1), ("name", FONT_NAME), ("style", style), ("height", float(height)))),
                               ("colour", colour), ("justification", just), ("case", "Original"))),
             ("type", kind), ("handleName", handle)]
    if text is not None:
        pairs.append(("text", text))
    return Obj(pairs)


def focus_child(w, h, accent=(255, 255, 255)):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "18ffffff"), ("outlineColour", argb(accent)),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)),
                 "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


def acts(overlay, qlink=True, double_click=True):
    a = []
    if qlink:
        a.append(action("Mouse Down", "Q-Link", "Data", ""))
    if double_click:
        a.append(action("Double Click", "Show Overlay", "Data", overlay))
    a.append(action("Enter Pressed", "Show Overlay", "Data", overlay))
    return a


VAL_H = 22


def knob_cell_def(strip, size, vcol, pill_dy, cellw=None):
    """Knob + value readout. The cell is the knob plus a strip below it (the printed name is in the background)."""
    w = cellw or max(size + 40, 150)
    h = size + pill_dy + VAL_H
    kx = (w - size) // 2
    children = [focus_child(w, h),
                entry("knob", "Knob", knob_filmstrip_data(strip, 127), "%d 0 %d %d" % (kx, size, size), "No", "Show", "Always"),
                entry("value", "Label", label("Value", argb(vcol), 21.0), "%d %d %d %d" % ((w - 96) // 2, size + pill_dy - 1, 96, VAL_H),
                      "No", "Show", "Always")]
    return component_definition(acts("knob overlay"), children, "00000000"), w, h


def lever_def(strip, size, frames):
    children = [focus_child(size, size),
                entry("lever", "Knob", knob_filmstrip_data(strip, frames, drag="Horizontal"), "0 0 %d %d" % (size, size),
                      "No", "Show", "Always")]
    return component_definition(acts("menu overlay"), children, "00000000")


def build_tui(widgets_by_tab, bgs, cell_defs):
    defs = list(cell_defs.items())
    bgc = "ff0e060a"
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), bgc)))

    def children_for(widgets):
        ch = []
        for i, wd in enumerate(widgets):
            p = wd["param"]
            remap = [("Data", H(p))]
            k = wd["kind"]
            if k == "knob":
                name = cell_name(wd)
                cw, chh = cell_defs_size[name]
                ch.append(entry(p, name, obj(("version", 1), ("handleName", "Data")),
                                "%d %d %d %d" % (wd["cx"] - cw // 2, wd["cy"] - wd["size"] // 2, cw, chh), "Yes", "Hide", "Always", remap=remap))
            elif k == "lever":
                size = wd.get("size", TOG)
                name = "lever_%s" % wd["strip"].split(".")[0]
                ch.append(entry(p + " lever", name, obj(("version", 1), ("handleName", "Data")),
                                "%d %d %d %d" % (wd["cx"] - size // 2, wd["cy"] - size // 2, size, size), "Yes", "Hide", "Always", remap=remap))
            elif k in ("legend", "pill"):
                bid, n = (wd["idx"], wd["n"]) if wd["n"] > 1 else (1, 1)
                ch.append(entry("%s %d" % (p, wd["idx"]), "Button", button_data(wd["img"] + "_on.png", wd["img"] + "_off.png", bid, n),
                                "%d %d %d %d" % (wd["x"], wd["y"], wd["w"], wd["h"]), "No", "Hide", "Always", remap=remap))
            elif k in ("stomp", "button"):
                s = wd["size"]
                on, off = (("stomp_on.png", "stomp_off.png") if k == "stomp" else (wd["on"], wd["off"]))
                ch.append(entry(p, "Button", button_data(on, off, 1, 1),
                                "%d %d %d %d" % (wd["cx"] - s // 2, wd["cy"] - s // 2, s, s), "No", "Hide", "Always", remap=remap))
            elif k == "led":
                s = wd["size"]
                strip = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", wd["strip"]),
                            ("numFrames", wd["frames"]), ("handleName", "Data"))
                ch.append(entry(p, "Image", strip, "%d %d %d %d" % (wd["cx"] - s // 2, wd["cy"] - s // 2, s, s), "No", "Hide", "Always", remap=remap))
            elif k == "ledover":
                s = wd["size"]
                img = obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", wd["img"]))
                ch.append(entry(p + " led", "Image", img, "%d %d %d %d" % (wd["cx"] - s // 2, wd["cy"] - s // 2, s, s), "No", "Show", "Always",
                                invalidating=["IndexedEnabling/1/2/%s" % H(p), "IndexedEnabling/1/2/%s" % H(wd["also"])]))
            elif k == "dip":
                ch.append(entry(p, "Button", button_data("dip_on.png", "dip_off.png", 1, 1),
                                "%d %d %d %d" % (wd["x"], wd["y"], wd["w"], wd["h"]), "No", "Hide", "Always", remap=remap))
        return ch

    tabs = []
    specs = [("PEDAL", 0, "bg_pedal.png", widgets_by_tab["face"], [face_qrect(FACE_X, c) for c in range(3)]),
             ("HIDDEN", 1, "bg_hidden.png", widgets_by_tab["face"], [face_qrect(HID_X, c) for c in range(3)]),
             ("DIPS", 2, "bg_dips.png", widgets_by_tab["dips"], [dip_qrect(g) for g in range(4)]),
             ("MIDI", 3, "bg_midi.png", widgets_by_tab["midi"], [midi_qrect(), step_qrect()])]
    for name, fk, bg, widgets, rects in specs:
        tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", fk), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], children_for(widgets), "ff0e060a", bg_image=bg)),
                        ("qlinkBoundsData", rects)))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 4), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff0e060a", bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    replacements = []
    for n, ch in CHOICES.items():
        replacements.append(obj(("key", H(n)), ("value", list(ch))))
    for n in BOOLS:
        replacements.append(obj(("key", H(n)), ("value", ["Off", "On"])))
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


cell_defs_size = {}


def cell_name(wd):
    return "knob_%s_%d_%d_%d" % (wd["strip"].split(".")[0], wd["size"], wd["pill"], wd.get("cellw", 0)) + ("_dark" if wd["vcol"] == HID_TEXT else "")


def face_qrect(panel_x, col):
    cx = cx_of(panel_x, col)
    h = HT - 20
    if panel_x == HID_X and col == 1:      # centre strip ends at the VOLUME / RAMP SPEED pills: even 12 px gap below
        h -= 39
    return "%d %d %d %d" % (cx - 98, 10, 196, h)


def dip_qrect(g):
    b, k0 = g // 2, (g % 2) * 4
    x0 = dip_x(b, k0) - 6
    x1 = dip_x(b, k0 + 3) + DIP_W + 6
    return "%d %d %d %d" % (x0, DIP_Y - 6, x1 - x0, DIP_H + 12)


def midi_qrect():
    return "%d %d %d %d" % (MIDI_X[0] - 84, MIDI_ROW_Y - 52, MIDI_X[3] - MIDI_X[0] + 168, 160)


def step_qrect():
    """Q-Link row 2 of the MIDI page: the STEP RATE knob, its caption and value."""
    top = STEP[1] - SMALL // 2                       # knob cell: knob + value pill (cellw 100); 8 px on every side
    return "%d %d %d %d" % (STEP[0] - 50 - 8, top - 8, 100 + 16, SMALL + 14 + VAL_H + 16)


def build_qlinks():
    def qmap_cols(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    def qmap_rows(rows):
        m = {}
        for r, params in enumerate(rows):
            for c, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    face = [["Time", "Modify Wet", "Wet Mode", "Wet On"], ["Mix", "Clock", "Routing", "Preset"],
            ["Length", "Modify Loop", "Loop Mode", "Loop On"]]
    # hidden centre column: knobs first (Q-Link rule), so VOLUME and RAMP SPEED; the SPREAD SOLO toggle is touch only
    hidden = [["Cross", "EQ", "Sync", "Freeze"], ["Balance", "Glue", "Volume", "Ramp Speed"],
              ["Fade", "Blend", "Cross Input", "Overdub"]]
    dips = [DIP_BANKS[0][1][0:4], DIP_BANKS[0][1][4:8], DIP_BANKS[1][1][0:4], DIP_BANKS[1][1][4:8]]
    entries = [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap_cols(face))),
               obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap_cols(hidden))),
               obj(("Tab", 3), ("SubTab", 1), ("Bank Direction", "RowTopDown"), ("Q-Links", qmap_rows(dips))),
               obj(("Tab", 4), ("SubTab", 1), ("Bank Direction", "RowTopDown"),
                   ("Q-Links", qmap_rows([["Volume", "Clk Div Wet", "Clk Div Loop", "Expression"], ["Step Rate"]]))),
               obj(("Tab", 5), ("SubTab", 1), ("Bank Direction", "RowTopDown"),
                   ("Q-Links", qmap_rows(bent_board.qlink_rows(bent_spec.SPEC))))]
    prog = qmap_rows([["Time", "Modify Wet", "Mix", "Clock"], ["Length", "Modify Loop", "Glue", "Volume"],
                      ["Cross", "EQ", "Balance", "Blend"], ["Fade", "Ramp Speed", "Wet On", "Loop On"]])
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", prog))


# ------------------------------------------------------------------------------------------------------------------
# Previews
# ------------------------------------------------------------------------------------------------------------------
DEMO = {"Volume": 64, "Time": 80, "Modify Wet": 50, "Wet Mode": 0, "Wet On": 1, "Mix": 64, "Clock": 76, "Routing": 1,
        "Preset": 1, "Length": 100, "Modify Loop": 32, "Loop Mode": 1, "Loop On": 1, "Cross": 30, "EQ": 48, "Sync": 1,
        "Freeze": 0, "Balance": 64, "Glue": 36, "Spread Solo": 1, "Ramp Speed": 64, "Fade": 127, "Blend": 0,
        "Cross Input": 1, "Overdub": 0, "Ramp Clock": 1, "Bounce": 1, "Spread": 1, "Trails": 1, "Dry Glue": 1,
        "MIDI Clock": 0, "Ramping": 1, "Clk Div Wet": 5, "Clk Div Loop": 5, "Expression": 0, "Exp Active": 0,
        "MIDI Ch": 2, "EQ Target": 0}
KNOB_RANGE = {"MIDI Ch": (1, 16), "Clk Div Wet": (0, 7), "Clk Div Loop": (0, 7)}
DEMO_TEXT = {"Volume": "+0.0 dB", "Time": "8.9 s", "Modify Wet": "Soup 50", "Mix": "64", "Clock": "16k", "Length": "x0.40",
             "Modify Loop": "Ambient", "Cross": "24 %", "EQ": "Dark 12", "Balance": "Even", "Glue": "28 %", "Fade": "No Fade",
             "Blend": "None", "Ramp Speed": "1.4 s", "Clk Div Wet": "1/4", "Clk Div Loop": "1/4", "Expression": "0", "MIDI Ch": "2",
             "Step Rate": "Auto"}


def norm_of(p):
    v = DEMO.get(p, 0)
    if p in CHOICES:
        return v / max(1, len(CHOICES[p]) - 1)
    lo, hi = KNOB_RANGE.get(p, (0, 127))
    if p in BOOLS:
        return float(v)
    return (v - lo) / (hi - lo)


def frame(img, k, frames):
    hh = img.height // frames
    return img.crop((0, k * hh, img.width, (k + 1) * hh))


def render_preview(bg, widgets, assets, qrect=None):
    im = bg.copy()
    d = ImageDraw.Draw(im, "RGBA")
    vf = font(FONT_SEMI, 17)
    for wd in widgets:
        p, k = wd["param"], wd["kind"]
        if k == "knob":
            s = wd["size"]
            fi = int(round(norm_of(p) * 126))
            im.alpha_composite(frame(assets[wd["strip"]], fi, 127), (wd["cx"] - s // 2, wd["cy"] - s // 2))
            py_ = wd["cy"] - s // 2 + s + wd["pill"]   # the pill itself is in the background
            tracked(d, (wd["cx"], py_ + VAL_H / 2), DEMO_TEXT.get(p, str(DEMO.get(p, ""))), vf, rgba(wd["vcol"]), track=0.5)
        elif k == "lever":
            s = wd.get("size", TOG)
            n = wd["frames"]
            fi = int(round(norm_of(p) * (n - 1)))
            im.alpha_composite(frame(assets[wd["strip"]], fi, n), (wd["cx"] - s // 2, wd["cy"] - s // 2))
        elif k in ("legend", "pill"):
            if wd["n"] > 1:
                on = int(round(norm_of(p) * (wd["n"] - 1))) == wd["idx"]
            else:
                on = norm_of(p) >= 0.5
            im.alpha_composite(assets[wd["img"] + ("_on.png" if on else "_off.png")], (wd["x"], wd["y"]))
        elif k in ("stomp", "button"):
            s = wd["size"]
            on = norm_of(p) >= 0.5
            img = assets["stomp_on.png" if on else "stomp_off.png"] if k == "stomp" else assets[wd["on"] if on else wd["off"]]
            im.alpha_composite(img, (wd["cx"] - s // 2, wd["cy"] - s // 2))
        elif k == "led":
            s = wd["size"]
            im.alpha_composite(frame(assets[wd["strip"]], int(DEMO.get(p, 0)), wd["frames"]), (wd["cx"] - s // 2, wd["cy"] - s // 2))
        elif k == "ledover":
            s = wd["size"]
            if DEMO.get(p, 0) and DEMO.get(wd["also"], 0):
                im.alpha_composite(assets[wd["img"]], (wd["cx"] - s // 2, wd["cy"] - s // 2))
        elif k == "dip":
            im.alpha_composite(assets["dip_on.png" if DEMO.get(p, 0) else "dip_off.png"], (wd["x"], wd["y"]))
    if qrect:
        x, y, w, h = map(int, qrect.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


# ------------------------------------------------------------------------------------------------------------------
def dump_compact(value):
    if isinstance(value, Obj):
        return "{" + ",".join(json.dumps(str(k)) + ":" + dump_compact(v) for k, v in value) + "}"
    if isinstance(value, (list, tuple)):
        return "[" + ",".join(dump_compact(v) for v in value) + "]"
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, (int, float)):
        return repr(value) if isinstance(value, float) else str(value)
    return json.dumps(value, ensure_ascii=False)


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        for i, (a, b) in enumerate(zip(names, PARAMS)):
            if a != b:
                sys.exit('make_skin: parameter %d is "%s", the skin expects "%s"' % (i, a, b))
        sys.exit("make_skin: the plugin has %d parameters, the skin expects %d" % (len(names), len(PARAMS)))
    for p in params:
        if p["name"] in CHOICES and p.get("choices") and p["choices"] != CHOICES[p["name"]]:
            sys.exit("make_skin: choices of %s differ: %s" % (p["name"], p["choices"]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--marker-font", default="sedgwick", help="sedgwick (ships) or a path to a font for mock-ups only")
    a = ap.parse_args()
    if a.marker_font != "sedgwick":
        bent_board.set_marker_font("slopdogz", a.marker_font)
    check_params(a.params)
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    save("knob_face.png", knob_strip(KNOB))
    save("knob_clock.png", knob_strip(CLOCK_KNOB))
    save("knob_small.png", knob_strip(SMALL))
    save("knob_mid.png", knob_strip(MIDI_KNOB))
    save("tog3_lcr.png", toggle_strip(TOG, [-1, 0, 1]))
    save("tog3_rcl.png", toggle_strip(TOG, [1, 0, -1]))
    save("tog3_small.png", toggle_strip(52, [-1, 0, 1]))
    save("stomp_off.png", stomp(FS))
    save("stomp_on.png", stomp(FS, pressed=True))
    save("led_wet.png", led_strip(34, [None, RED_LED]))
    save("led_freeze.png", led_strip(34, [(180, 230, 255)]))
    save("led_loop.png", led_strip(34, [(120, 60, 50), RED_LED]))      # off = always listening: a faint glow
    save("led_dub.png", led_strip(34, [(255, 160, 40)]))
    for wd in face_widgets():
        if wd["kind"] == "legend":
            for on in (0, 1):
                save(wd["img"] + ("_on.png" if on else "_off.png"),
                     label_button(wd["text"], on, wd["w"], wd["h"], wd["rotated"], (wd["fg"], wd["hi"]), wd.get("size", 15)))
    for nm, txt, col in (("freeze", "FREEZE", (176, 222, 255)), ("dub", "OVERDUB", (255, 160, 60))):
        for on in (True, False):
            save("btn_%s_%s.png" % (nm, "on" if on else "off"),
                 round_button(86, txt, on, col, ring=HID_LINE, off_fill=(30, 30, 34), off_text=HID_TEXT))
    # TAP and SAVE act on every touch (the parameter just flips), so both images are the same
    tap_img = round_button(110, "TAP", False, (255, 120, 110), ring=PRINT, off_fill=PRINT_DARK, off_text=PRINT)
    save("btn_tap_on.png", tap_img)
    save("btn_tap_off.png", tap_img)
    for wd in midi_widgets():
        if wd["kind"] == "pill":
            momentary = wd["param"] in ("Save Left", "Save Right")
            save(wd["img"] + "_on.png", pill_button(wd["text"], not momentary, wd["w"], wd["h"], PRINT_DARK))
            save(wd["img"] + "_off.png", pill_button(wd["text"], False, wd["w"], wd["h"], PRINT_DARK))
    save("dip_on.png", dip_switch(True, DIP_W, DIP_H))
    save("dip_off.png", dip_switch(False, DIP_W, DIP_H))
    for name, rgba_ in (("pill_val.png", (70, 0, 16, 120)), ("pill_val_dark.png", (255, 255, 255, 26))):
        big = Image.new("RGBA", (96 * SS, VAL_H * SS), (0, 0, 0, 0))
        ImageDraw.Draw(big).rounded_rectangle([0, 0, 96 * SS - 1, VAL_H * SS - 1], radius=VAL_H * SS // 2, fill=rgba_)
        save(name, downsample(big, 96, VAL_H))

    bg_pedal, bg_hidden = draw_pedal_tab(False), draw_pedal_tab(True)
    bg_dips, bg_midi = draw_dips_tab(), draw_midi_tab()
    # Value pills are printed into the backgrounds (an Image widget under the value label was not drawn on the MPC)
    for bg, widgets in ((bg_pedal, face_widgets()), (bg_hidden, face_widgets()), (bg_midi, midi_widgets())):
        for wd in widgets:
            if wd["kind"] == "knob":
                pill = assets["pill_val_dark.png" if wd["vcol"] == HID_TEXT else "pill_val.png"]
                bg.alpha_composite(pill, (wd["cx"] - 48, wd["cy"] - wd["size"] // 2 + wd["size"] + wd["pill"]))
    for n, im in (("bg_pedal.png", bg_pedal), ("bg_hidden.png", bg_hidden), ("bg_dips.png", bg_dips), ("bg_midi.png", bg_midi)):
        im.convert("RGB").save(os.path.join(a.out, n), optimize=True)

    # BENT page: the circuit-bent board (tools/bent_board.py + tools/bent_spec.py)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    cell_defs = {}
    for wd in face_widgets() + midi_widgets():
        if wd["kind"] == "knob":
            name = cell_name(wd)
            if name not in cell_defs:
                cd, cw, chh = knob_cell_def(wd["strip"], wd["size"], wd["vcol"], wd["pill"], wd.get("cellw"))
                cell_defs[name] = cd
                cell_defs_size[name] = (cw, chh)
        if wd["kind"] == "lever":
            name = "lever_%s" % wd["strip"].split(".")[0]
            cell_defs[name] = lever_def(wd["strip"], wd.get("size", TOG), wd["frames"])
    tui = build_tui({"face": face_widgets(), "dips": dips_widgets(), "midi": midi_widgets()}, None, cell_defs)
    with open(os.path.join(a.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(tui) + "\n")
    with open(os.path.join(a.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_qlinks()) + "\n")

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        for name, bg, wg, qr in (("PEDAL", bg_pedal, face_widgets(), face_qrect(FACE_X, 0)),
                                 ("HIDDEN", bg_hidden, face_widgets(), face_qrect(HID_X, 1)),
                                 ("DIPS", bg_dips, dips_widgets(), dip_qrect(0)),
                                 ("MIDI", bg_midi, midi_widgets(), midi_qrect())):
            render_preview(bg, wg, assets, qr).convert("RGB").save(os.path.join(a.preview, "DownBad - %s.png" % name))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "DownBad - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()

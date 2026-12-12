# -*- coding: utf-8 -*-
"""English-only wiring diagram: ESP32-S3 SuperMini -> LM393 (HW-103).

Routing is planned so that no wire crosses another one:
  red    drop at x=700   (3V3  -> VCC)
  black  drop at x=740   (GND  -> GND)
  yellow drop at x=775   (GPIO4 -> DO)
"""
import numpy as np
from PIL import Image, ImageDraw, ImageFont

FR = "C:/Windows/Fonts/arial.ttf"
FB = "C:/Windows/Fonts/arialbd.ttf"


def fnt(sz, bold=False):
    return ImageFont.truetype(FB if bold else FR, sz)


W, H = 1800, 960
canvas = Image.new("RGB", (W, H), "white")
d = ImageDraw.Draw(canvas)

INK = (15, 23, 42)
SUB = (71, 85, 105)
RED = (220, 38, 38)
BLK = (31, 41, 55)
YEL = (202, 138, 4)
GRY = (148, 163, 184)

# ---------------- board ----------------
board = Image.open("board_front.png").convert("RGB")
BW = 470
BS = BW / board.width
board = board.resize((BW, int(board.height * BS)), Image.LANCZOS)
bx, by = 130, 190
canvas.paste(board, (bx, by))


def bp(x, y):
    return (bx + x * BS, by + y * BS)


P_3V3 = bp(454, 236)
P_GND = bp(454, 173)
P_IO4 = bp(64, 403)

# ---------------- module ----------------
mod = Image.open("lm393_clean.png").convert("RGB")
ORIG_W = mod.width
MW = 900
MS = MW / mod.width
mod = mod.resize((MW, int(mod.height * MS)), Image.LANCZOS)
mod = mod.transpose(Image.FLIP_LEFT_RIGHT)
MH = mod.height


def blend_patch(img, x0, y0, x1, y1, pad=7):
    a = np.array(img).astype(np.float32)
    w = a.shape[1]
    for y in range(y0, y1):
        left = a[y, max(0, x0 - pad):x0].mean(axis=0)
        right = a[y, x1:min(w, x1 + pad)].mean(axis=0)
        n = x1 - x0
        for i in range(n):
            t = i / max(1, n - 1)
            a[y, x0 + i] = left * (1 - t) + right * t
    return Image.fromarray(a.clip(0, 255).astype(np.uint8))


mod = blend_patch(mod, 234, 63, 304, 100)
mod = blend_patch(mod, 234, 174, 300, 210)
dm = ImageDraw.Draw(mod)
fs = ImageFont.truetype(FB, 27)


def silk(txt, cx, cy):
    bb = dm.textbbox((0, 0), txt, font=fs)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    dm.text((cx - tw / 2 - bb[0], cy - th / 2 - bb[1]), txt, font=fs, fill=(255, 255, 255))


silk("PWR", 269, 82)
silk("OUT", 267, 192)

mx, my = 790, 390
canvas.paste(mod, (mx, my))


def mp(x, y):
    return (mx + (ORIG_W - x) * MS, my + y * MS)


PIN_X = mp(801, 0)[0] + 4
P_AO   = (PIN_X, mp(0, 65)[1])
P_DO   = (PIN_X, mp(0, 111)[1])
P_GNDM = (PIN_X, mp(0, 154)[1])
P_VCC  = (PIN_X, mp(0, 201)[1])

# ---------------- wires ----------------
LW = 9


def path(pts, color):
    d.line(pts, fill=color, width=LW, joint="curve")
    r = LW // 2
    for p in (pts[0], pts[-1]):
        d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=color)


path([P_3V3, (700, P_3V3[1]), (700, P_VCC[1]), P_VCC], RED)
path([P_GND, (740, P_GND[1]), (740, P_GNDM[1]), P_GNDM], BLK)
path([P_IO4, (76, P_IO4[1]), (76, 150), (775, 150), (775, P_DO[1]), P_DO], YEL)

# ---------------- rings ----------------
def ring(p, color, r=17, wd=5):
    d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], outline=color, width=wd)


ring(P_3V3, RED)
ring(P_GND, BLK)
ring(P_IO4, YEL)
ring(P_VCC, RED, 14, 4)
ring(P_GNDM, BLK, 14, 4)
ring(P_DO, YEL, 14, 4)

d.line([P_AO[0] - 12, P_AO[1] - 12, P_AO[0] + 12, P_AO[1] + 12], fill=GRY, width=5)
d.line([P_AO[0] - 12, P_AO[1] + 12, P_AO[0] + 12, P_AO[1] - 12], fill=GRY, width=5)

# ---------------- text ----------------
def label(xy, text, color, size=26, bold=True, anchor="la"):
    d.text(xy, text, font=fnt(size, bold), fill=color, anchor=anchor)


label((130, 58), "Wiring: ESP32-S3 SuperMini to LM393 module (HW-103)", INK, 34, True)
label((130, 106), "3 jumper wires, no soldering. VCC must go to 3V3, never to 5V.", SUB, 21, False)

label((bx + BW / 2, by + board.height * BS + 34), "ESP32-S3 SuperMini", INK, 27, True, "ma")
label((mx + MW / 2, my + MH + 42), "LM393 comparator module (HW-103)", INK, 27, True, "ma")
label((mx + MW / 2, my + MH + 74),
      "Photo flipped left-right so the pins face the board. Pin order top to bottom is still AO - DO - GND - VCC.",
      SUB, 17, False, "ma")
label((mx + MW / 2, my + MH + 100),
      "2-pin terminal on the right goes to the HW-080 fork probe with the 2-core cable. No polarity.",
      SUB, 17, False, "ma")

label((632, P_3V3[1] + 29), "3V3", RED, 25, True, "mm")
label((632, P_GND[1] - 33), "GND", BLK, 25, True, "mm")
label((14, P_IO4[1] - 17), "GPIO4", (161, 98, 7), 18, True, "lm")

label((672, P_VCC[1] + 9), "VCC", RED, 22, True, "ra")
label((672, P_GNDM[1] + 9), "GND", BLK, 22, True, "ra")
label((672, P_DO[1] + 9), "DO", YEL, 22, True, "ra")
label((672, P_AO[1] + 2), "AO", GRY, 21, True, "ra")
label((672, P_AO[1] + 24), "not used", GRY, 15, False, "ra")

# ---------------- legend ----------------
ly = 894
d.line([130, ly - 34, 1710, ly - 34], fill=(226, 232, 240), width=2)
label((130, ly + 2), "Legend", INK, 22, True, "lm")
items = [(RED, "3V3 power"), (BLK, "GND"), (YEL, "DO digital signal"), (GRY, "not connected")]
x = 240
for col, txt in items:
    d.rounded_rectangle([x, ly - 11, x + 28, ly + 17], 7, fill=col)
    label((x + 40, ly + 3), txt, SUB, 20, False, "lm")
    x += 330

canvas.save("wiring_en.png")
print("saved", canvas.size)

# -*- coding: utf-8 -*-
"""COMPLETE English wiring diagram (1800 x 1460):

  Row 1:  ESP32-S3 SuperMini --3 jumper wires--> LM393 module (HW-103)
  Row 2:  LM393 2-pin terminal --2-core cable--> HW-080 fork probe -> fish tank

No two wires cross.
"""
import numpy as np
from PIL import Image, ImageDraw, ImageFont

FR = "C:/Windows/Fonts/arial.ttf"
FB = "C:/Windows/Fonts/arialbd.ttf"


def fnt(sz, bold=False):
    return ImageFont.truetype(FB if bold else FR, sz)


W, H = 1800, 1460
cv = Image.new("RGB", (W, H), "white")
d = ImageDraw.Draw(cv)

INK = (15, 23, 42)
SUB = (71, 85, 105)
RED = (220, 38, 38)
BLK = (31, 41, 55)
YEL = (202, 138, 4)
GRY = (148, 163, 184)
ORG = (245, 158, 11)
GLASS = (100, 116, 139)
WATER = (186, 230, 253)
SURF = (56, 189, 248)


def label(xy, text, color, size=24, bold=True, anchor="la"):
    d.text(xy, text, font=fnt(size, bold), fill=color, anchor=anchor)


# =========================================================
# ROW 1 - ESP32 board
# =========================================================
board = Image.open("board_front.png").convert("RGB")
BW = 440
BS = BW / board.width
board = board.resize((BW, int(board.height * BS)), Image.LANCZOS)
bx, by = 60, 190
cv.paste(board, (bx, by))
BH = board.height


def bp(x, y):
    return (bx + x * BS, by + y * BS)


P_3V3 = bp(454, 236)
P_GND = bp(454, 173)
P_IO4 = bp(64, 403)

# =========================================================
# ROW 1 - LM393 module (mirrored so pins face the board)
# =========================================================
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
fsilk = ImageFont.truetype(FB, 27)


def silk(txt, cx, cy):
    bb = dm.textbbox((0, 0), txt, font=fsilk)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    dm.text((cx - tw / 2 - bb[0], cy - th / 2 - bb[1]), txt, font=fsilk, fill=(255, 255, 255))


silk("PWR", 269, 82)
silk("OUT", 267, 192)

mx, my = 790, 420
cv.paste(mod, (mx, my))


def mp(x, y):
    return (mx + (ORIG_W - x) * MS, my + y * MS)


PIN_X = mp(801, 0)[0] + 4
P_AO   = (PIN_X, mp(0, 65)[1])
P_DO   = (PIN_X, mp(0, 111)[1])
P_GNDM = (PIN_X, mp(0, 154)[1])
P_VCC  = (PIN_X, mp(0, 201)[1])

T_R = mp(20, 0)[0]
T_Y = (mp(0, 100)[1] + mp(0, 180)[1]) / 2

# =========================================================
# jumper wires
# =========================================================
LW = 9


def wire(pts, color, w=LW):
    d.line(pts, fill=color, width=w, joint="curve")
    r = w // 2
    for p in (pts[0], pts[-1]):
        d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=color)


wire([P_3V3, (700, P_3V3[1]), (700, P_VCC[1]), P_VCC], RED)
wire([P_GND, (740, P_GND[1]), (740, P_GNDM[1]), P_GNDM], BLK)
wire([P_IO4, (46, P_IO4[1]), (46, 150), (775, 150), (775, P_DO[1]), P_DO], YEL)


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

# =========================================================
# ROW 2 - fish tank
# =========================================================
TX0, TY0, TX1, TY1 = 780, 900, 1560, 1340
SURFACE = 1000
WARN = 1190

d.rectangle([TX0, TY0, TX1, TY1], fill=(250, 252, 255), outline=GLASS, width=5)
d.rectangle([TX0 + 5, SURFACE, TX1 - 5, TY1 - 5], fill=WATER)
d.line([TX0 + 3, SURFACE, TX1 - 3, SURFACE], fill=SURF, width=3)

x = TX0 + 10
while x < TX1 - 10:
    d.line([x, WARN, min(x + 16, TX1 - 10), WARN], fill=ORG, width=3)
    x += 28

# fish
d.ellipse([820, 1240, 900, 1290], fill=(251, 146, 60))
d.polygon([(900, 1265), (938, 1240), (938, 1290)], fill=(251, 146, 60))
d.ellipse([840, 1254, 848, 1262], fill=(255, 255, 255))
d.ellipse([842, 1256, 847, 1261], fill=(15, 23, 42))

# =========================================================
# HW-080 probe (hanging on the right side of the tank)
# =========================================================
HX0, HY0, HX1, HY1 = 1400, 906, 1500, 976
d.rounded_rectangle([HX0, HY0, HX1, HY1], 9, fill=(30, 41, 59), outline=(15, 23, 42), width=3)

for sx in (1416, 1464):
    d.rounded_rectangle([sx, HY1 - 4, sx + 26, WARN], 5, fill=(221, 211, 180), outline=(184, 172, 136), width=2)
    for cy in range(HY1 + 22, WARN - 12, 34):
        d.ellipse([sx + 9, cy, sx + 17, cy + 8], fill=(196, 184, 150))

# clip
d.rounded_rectangle([1374, 866, 1422, 916], 7, fill=GLASS, outline=(71, 85, 105), width=2)
d.line([1392, 866, 1392, 842], fill=GLASS, width=5)
d.line([1404, 866, 1404, 842], fill=GLASS, width=5)

# =========================================================
# 2-core cable: module terminal -> probe head
# =========================================================
CAB = [(T_R + 2, T_Y), (1720, T_Y), (1720, 840), (1450, 840), (1450, HY0 + 3)]
wire(CAB, ORG, 10)
d.ellipse([T_R - 6, T_Y - 13, T_R + 20, T_Y + 13], fill=(251, 191, 36))

# =========================================================
# text
# =========================================================
label((60, 40), "Complete wiring:  ESP32-S3 SuperMini  ->  LM393 module  ->  HW-080 probe  ->  fish tank",
      INK, 29, True)
label((60, 86), "3 jumper wires and 1 two-core probe cable. No soldering. VCC goes to 3V3, never to 5V.",
      SUB, 20, False)

label((bx + BW / 2, by + BH + 30), "ESP32-S3 SuperMini", INK, 25, True, "ma")
label((mx + MW / 2, my + MH + 38), "LM393 module (HW-103)", INK, 25, True, "ma")
label((mx + MW / 2, my + MH + 66),
      "Photo flipped left-right so the pins face the board. Pin order top to bottom is still AO - DO - GND - VCC.",
      SUB, 16, False, "ma")

label((632, P_3V3[1] + 29), "3V3", RED, 24, True, "mm")
label((632, P_GND[1] - 33), "GND", BLK, 24, True, "mm")
label((6, P_IO4[1] + 24), "GPIO4", (161, 98, 7), 17, True, "lm")

label((672, P_VCC[1] + 8), "VCC", RED, 21, True, "ra")
label((672, P_GNDM[1] + 8), "GND", BLK, 21, True, "ra")
label((672, P_DO[1] + 8), "DO", YEL, 21, True, "ra")
label((672, P_AO[1] + 1), "AO", GRY, 20, True, "ra")
label((672, P_AO[1] + 22), "not used", GRY, 14, False, "ra")

label((1585, 812), "2-core cable (from the kit)", (161, 98, 7), 17, False, "ma")
label((1385, 942), "HW-080 fork probe", INK, 18, True, "ra")
label((1352, 872), "clip", SUB, 17, False, "ra")
d.line([1358, 878, 1371, 884], fill=GRY, width=2)

label((TX0 + 14, 982), "water level", SURF, 17, True, "lm")
label((TX0 + 14, 1172), "warning level", (180, 83, 9), 17, True, "lm")
label(((TX0 + TX1) / 2, 1362), "fish tank", INK, 25, True, "ma")


# =========================================================
# how it works callout
# =========================================================
BX0, BY0, BX1, BY1 = 60, 1075, 720, 1268
d.rounded_rectangle([BX0, BY0, BX1, BY1], 12, fill=(248, 250, 252), outline=(203, 213, 225), width=2)
label((BX0 + 26, BY0 + 26), "HOW IT WORKS", (100, 116, 139), 16, True)
label((BX0 + 26, BY0 + 58), "Water covers both strips  ->  DO is LOW (0)", INK, 18, False)
label((BX0 + 26, BY0 + 92), "Level drops below the tips  ->  DO is HIGH (1)", INK, 18, False)
label((BX0 + 26, BY0 + 134), "That is the one signal your board reads on GPIO4.", SUB, 16, False)

# =========================================================
# legend
# =========================================================
ly = 1425
d.line([60, ly - 32, 1740, ly - 32], fill=(226, 232, 240), width=2)
label((60, ly + 2), "Legend", INK, 20, True, "lm")
items = [(RED, "3V3 power"), (BLK, "GND"), (YEL, "DO signal"),
         (ORG, "probe cable"), (GRY, "not connected")]
x = 170
for col, txt in items:
    d.rounded_rectangle([x, ly - 9, x + 26, ly + 15], 6, fill=col)
    label((x + 36, ly + 3), txt, SUB, 18, False, "lm")
    x += 300

cv.save("wiring_full_en.png")
print("saved", cv.size)

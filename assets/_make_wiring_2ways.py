# -*- coding: utf-8 -*-
"""Generate TWO English wiring diagrams:

  Option A - Always-on : VCC -> 3V3   (24/7 powered, simplest)
  Option B - Switched  : VCC -> GPIO6 (probe powered only during a reading)

Shared layout: ESP32 board (left) -> LM393 module (middle) -> probe -> fish tank.
"""
import numpy as np
from PIL import Image, ImageDraw, ImageFont

FR = "C:/Windows/Fonts/arial.ttf"
FB = "C:/Windows/Fonts/arialbd.ttf"

INK = (15, 23, 42)
SUB = (71, 85, 105)
RED = (220, 38, 38)
BLK = (31, 41, 55)
YEL = (202, 138, 4)
GRY = (148, 163, 184)
ORG = (245, 158, 11)
GRN = (22, 163, 74)
GLASS = (100, 116, 139)
WATER = (186, 230, 253)
SURF = (56, 189, 248)


def fnt(sz, bold=False):
    return ImageFont.truetype(FB if bold else FR, sz)


def build(option, outfile):
    W, H = 1800, 1500
    cv = Image.new("RGB", (W, H), "white")
    d = ImageDraw.Draw(cv)

    def label(xy, text, color, size=24, bold=True, anchor="la"):
        d.text(xy, text, font=fnt(size, bold), fill=color, anchor=anchor)

    # ---------------- ESP32 ----------------
    board = Image.open("board_front.png").convert("RGB")
    BW = 440
    BS = BW / board.width
    board = board.resize((BW, int(board.height * BS)), Image.LANCZOS)
    bx, by = 60, 190
    cv.paste(board, (bx, by))
    BH = board.height

    def bp(x, y):
        return (bx + x * BS, by + y * BS)

    P_3V3 = bp(454, 228)
    P_GND = bp(454, 167)
    P_IO4 = bp(64, 406)
    P_IO6 = bp(64, 528)          # left column, 8th pad, silkscreen "6"

    # ---------------- LM393 ----------------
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
    P_AO = (PIN_X, mp(0, 65)[1])
    P_DO = (PIN_X, mp(0, 111)[1])
    P_GNDM = (PIN_X, mp(0, 154)[1])
    P_VCC = (PIN_X, mp(0, 201)[1])

    T_R = mp(20, 0)[0]
    T_Y = (mp(0, 100)[1] + mp(0, 180)[1]) / 2

    # ---------------- wires ----------------
    LW = 9

    def wire(pts, color, w=LW):
        d.line(pts, fill=color, width=w, joint="curve")
        r = w // 2
        for p in (pts[0], pts[-1]):
            d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=color)

    def ring(p, color, r=17, wd=5):
        d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], outline=color, width=wd)

    # GND + DO are identical in both options
    wire([P_GND, (740, P_GND[1]), (740, P_GNDM[1]), P_GNDM], BLK)
    wire([P_IO4, (46, P_IO4[1]), (46, 150), (775, 150), (775, P_DO[1]), P_DO], YEL)

    if option == "A":
        # VCC straight from 3V3
        wire([P_3V3, (700, P_3V3[1]), (700, P_VCC[1]), P_VCC], RED)
        ring(P_3V3, RED)
        vcc_label = "3V3"
        vcc_label_pos = (632, P_3V3[1] + 29)
        power_src = P_3V3
    else:
        # VCC from GPIO6: down the left edge, along the gap under the board,
        # then up the narrow channel between board and module
        path = [P_IO6, (18, P_IO6[1]), (18, 1050), (520, 1050), (520, P_VCC[1]), P_VCC]
        wire(path, RED)
        ring(P_IO6, RED)
        vcc_label = None
        vcc_label_pos = None
        power_src = P_IO6

    ring(P_GND, BLK)
    ring(P_IO4, YEL)
    ring(P_VCC, RED, 14, 4)
    ring(P_GNDM, BLK, 14, 4)
    ring(P_DO, YEL, 14, 4)

    d.line([P_AO[0] - 12, P_AO[1] - 12, P_AO[0] + 12, P_AO[1] + 12], fill=GRY, width=5)
    d.line([P_AO[0] - 12, P_AO[1] + 12, P_AO[0] + 12, P_AO[1] - 12], fill=GRY, width=5)

    # ---------------- fish tank ----------------
    TX0, TY0, TX1, TY1 = 780, 940, 1560, 1380
    SURFACE = 1040
    WARN = 1230

    d.rectangle([TX0, TY0, TX1, TY1], fill=(250, 252, 255), outline=GLASS, width=5)
    d.rectangle([TX0 + 5, SURFACE, TX1 - 5, TY1 - 5], fill=WATER)
    d.line([TX0 + 3, SURFACE, TX1 - 3, SURFACE], fill=SURF, width=3)

    x = TX0 + 10
    while x < TX1 - 10:
        d.line([x, WARN, min(x + 16, TX1 - 10), WARN], fill=ORG, width=3)
        x += 28

    d.ellipse([820, 1280, 900, 1330], fill=(251, 146, 60))
    d.polygon([(900, 1305), (938, 1280), (938, 1330)], fill=(251, 146, 60))
    d.ellipse([840, 1294, 848, 1302], fill=(255, 255, 255))
    d.ellipse([842, 1296, 847, 1301], fill=(15, 23, 42))

    # ---------------- probe ----------------
    HX0, HY0, HX1, HY1 = 1400, 946, 1500, 1016
    d.rounded_rectangle([HX0, HY0, HX1, HY1], 9, fill=(30, 41, 59), outline=(15, 23, 42), width=3)

    for sx in (1416, 1464):
        d.rounded_rectangle([sx, HY1 - 4, sx + 26, WARN], 5, fill=(221, 211, 180), outline=(184, 172, 136), width=2)
        for cy in range(HY1 + 22, WARN - 12, 34):
            d.ellipse([sx + 9, cy, sx + 17, cy + 8], fill=(196, 184, 150))

    d.rounded_rectangle([1374, 906, 1422, 956], 7, fill=GLASS, outline=(71, 85, 105), width=2)
    d.line([1392, 906, 1392, 882], fill=GLASS, width=5)
    d.line([1404, 906, 1404, 882], fill=GLASS, width=5)

    CAB = [(T_R + 2, T_Y), (1720, T_Y), (1720, 880), (1450, 880), (1450, HY0 + 3)]
    wire(CAB, ORG, 10)
    d.ellipse([T_R - 6, T_Y - 13, T_R + 20, T_Y + 13], fill=(251, 191, 36))

    # ---------------- titles ----------------
    if option == "A":
        title = "Option A - Always on:  VCC to 3V3  (24/7 powered, simplest)"
        sub = "3 jumper wires and 1 two-core probe cable. No soldering. The module stays powered all the time."
        tag = "ALWAYS ON"
        tagcol = RED
    else:
        title = "Option B - Switched power:  VCC to GPIO6  (probe powered only while reading)"
        sub = "Same wiring except VCC. The board pulls GPIO6 high for ~150 ms per reading, then cuts power to the probe."
        tag = "SWITCHED"
        tagcol = GRN

    label((60, 40), title, INK, 28, True)
    label((60, 86), sub, SUB, 19, False)

    # option badge
    d.rounded_rectangle([60, 118, 60 + 132, 152], 8, fill=tagcol)
    label((126, 135), tag, (255, 255, 255), 17, True, "mm")
    label((1740, 135),
          "Same firmware for both options - it detects the wiring on boot.",
          SUB, 17, False, "rm")

    # ---------------- captions ----------------
    label((bx + BW / 2, by + BH + 30), "ESP32-S3 SuperMini", INK, 25, True, "ma")
    label((mx + MW / 2, my + MH + 38), "LM393 module (HW-103)", INK, 25, True, "ma")
    label((mx + MW / 2, my + MH + 66),
          "Photo flipped left-right so the pins face the board. Pin order top to bottom is still AO - DO - GND - VCC.",
          SUB, 16, False, "ma")

    if option == "A":
        label((632, P_3V3[1] + 29), "3V3", RED, 24, True, "mm")
    else:
        label((4, P_IO6[1] - 30), "GPIO6", RED, 17, True, "la")
        label((4, P_IO6[1] + 32), "switched", RED, 12, False, "la")

    label((632, P_GND[1] - 33), "GND", BLK, 24, True, "mm")
    label((6, P_IO4[1] + 24), "GPIO4", (161, 98, 7), 17, True, "lm")

    if option == "A":
        label((672, P_VCC[1] + 8), "VCC", RED, 21, True, "ra")
    else:
        # 方案 B 的红线从左侧进入 VCC，标签上移避让
        label((672, P_VCC[1] - 26), "VCC", RED, 21, True, "ra")
    label((672, P_GNDM[1] + 8), "GND", BLK, 21, True, "ra")
    label((672, P_DO[1] + 8), "DO", YEL, 21, True, "ra")
    label((672, P_AO[1] + 1), "AO", GRY, 20, True, "ra")
    label((672, P_AO[1] + 22), "not used", GRY, 14, False, "ra")

    label((1585, 852), "2-core cable (from the kit)", (161, 98, 7), 17, False, "ma")
    label((1385, 982), "HW-080 fork probe", INK, 18, True, "ra")
    label((1352, 912), "clip", SUB, 17, False, "ra")
    d.line([1358, 918, 1371, 924], fill=GRY, width=2)

    label((TX0 + 14, 1022), "water level", SURF, 17, True, "lm")
    label((TX0 + 14, 1212), "warning level", (180, 83, 9), 17, True, "lm")
    label(((TX0 + TX1) / 2, 1402), "fish tank", INK, 25, True, "ma")

    # ---------------- callout ----------------
    BX0, BY0, BX1, BY1 = 60, 1115, 720, 1330
    d.rounded_rectangle([BX0, BY0, BX1, BY1], 12, fill=(248, 250, 252), outline=(203, 213, 225), width=2)
    label((BX0 + 26, BY0 + 22), "HOW IT WORKS", (100, 116, 139), 16, True)
    label((BX0 + 26, BY0 + 52), "Water covers both strips  ->  DO is LOW (0)", INK, 17, False)
    label((BX0 + 26, BY0 + 82), "Level drops below the tips  ->  DO is HIGH (1)", INK, 17, False)
    label((BX0 + 26, BY0 + 118), "That is the one signal your board reads on GPIO4.", SUB, 15, False)

    if option == "A":
        label((BX0 + 26, BY0 + 152), "VCC sits on 3V3, so the probe is powered 24/7.", SUB, 15, False)
        label((BX0 + 26, BY0 + 178), "Simple, but DC electrolysis slowly darkens the strips.", (180, 83, 9), 15, False)
    else:
        label((BX0 + 26, BY0 + 152), "GPIO6 powers the module only ~150 ms per reading.", SUB, 15, False)
        label((BX0 + 26, BY0 + 178), "The probe is dead the rest of the time, so it barely corrodes.", GRN, 15, False)

    # ---------------- legend ----------------
    ly = 1462
    d.line([60, ly - 30, 1740, ly - 30], fill=(226, 232, 240), width=2)
    label((60, ly + 2), "Legend", INK, 20, True, "lm")
    items = [(RED, "VCC (from 3V3)" if option == "A" else "VCC (from GPIO6)"),
             (BLK, "GND"), (YEL, "DO signal"),
             (ORG, "probe cable"), (GRY, "not connected")]
    x = 170
    for col, txt in items:
        d.rounded_rectangle([x, ly - 9, x + 26, ly + 15], 6, fill=col)
        label((x + 36, ly + 3), txt, SUB, 17, False, "lm")
        x += 300

    cv.save(outfile)
    print("saved", outfile, cv.size)


build("A", "wiring_optionA_alwayson.png")
build("B", "wiring_optionB_switched.png")

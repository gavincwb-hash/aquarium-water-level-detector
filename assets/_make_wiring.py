# -*- coding: utf-8 -*-
"""生成实物接线总图 wiring_photo.png

注意：模块图做的是「左右翻转」，目的是让 4 个针脚朝向 ESP32 板，
方便画连线。左右翻转不会改变针脚的上下顺序：
从上往下仍然是  AO → DO → GND → VCC。
翻转后板上的 PWR / OUT 丝印会反写，所以下面会把这两处丝印擦掉重画。
"""
import numpy as np
from PIL import Image, ImageDraw, ImageFont

F  = "C:/Windows/Fonts/msyh.ttc"
FB = "C:/Windows/Fonts/msyhbd.ttc"

def fnt(sz, bold=False):
    return ImageFont.truetype(FB if bold else F, sz)

W, H = 1800, 960
canvas = Image.new("RGB", (W, H), "white")
d = ImageDraw.Draw(canvas)

INK = (15, 23, 42)
SUB = (71, 85, 105)
RED = (220, 38, 38)
BLK = (31, 41, 55)
YEL = (222, 165, 6)
GRN = (34, 197, 94)

# ---------------- 板卡 ----------------
board = Image.open("board_front.png").convert("RGB")
BS = 500 / board.width
board = board.resize((500, int(board.height * BS)), Image.LANCZOS)
bx, by = 110, 150
canvas.paste(board, (bx, by))

def bp(x, y):
    return (bx + x * BS, by + y * BS)

P_3V3 = bp(454, 236)
P_GND = bp(454, 173)
P_IO4 = bp(64, 403)

# ---------------- 模块（裁白边 + 水平翻转，让 4 针朝左） ----------------
mod = Image.open("lm393_clean.png").convert("RGB")
ORIG_W = mod.width
MW = 900
MS = MW / mod.width
mod = mod.resize((MW, int(mod.height * MS)), Image.LANCZOS)
MOD_W = mod.width
mod = mod.transpose(Image.FLIP_LEFT_RIGHT)
MH = mod.height


def blend_patch(img, x0, y0, x1, y1, pad=7):
    """用左右两侧的板色逐行插值填平一块区域，保留纵向的光照渐变。"""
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


# 擦掉翻转后反写的 PWR / OUT 丝印（坐标为模块本地坐标）
mod = blend_patch(mod, 234, 63, 304, 100)
mod = blend_patch(mod, 234, 174, 300, 210)

dm = ImageDraw.Draw(mod)
fb = ImageFont.truetype("C:/Windows/Fonts/arialbd.ttf", 27)


def silk(txt, cx, cy):
    bb = dm.textbbox((0, 0), txt, font=fb)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    dm.text((cx - tw / 2 - bb[0], cy - th / 2 - bb[1]), txt, font=fb, fill=(255, 255, 255))


silk("PWR", 269, 82)
silk("OUT", 267, 192)

mx, my = 760, 350
canvas.paste(mod, (mx, my))


def mp(x, y):
    return (mx + (ORIG_W - x) * MS, my + y * MS)


# 丝印针脚顺序（从上往下）：AO → DO → GND → VCC
PIN_X = mp(801, 0)[0] + 4
P_AO   = (PIN_X, mp(0, 65)[1])
P_DO   = (PIN_X, mp(0, 111)[1])
P_GNDM = (PIN_X, mp(0, 154)[1])
P_VCC  = (PIN_X, mp(0, 201)[1])

# ---------------- 连线 ----------------
LW = 9

def path(pts, color):
    d.line(pts, fill=color, width=LW, joint="curve")
    r = LW // 2
    for p in (pts[0], pts[-1]):
        d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=color)

path([P_3V3, (700, P_3V3[1]), (700, P_VCC[1]), P_VCC], RED)
path([P_GND, (730, P_GND[1]), (730, P_GNDM[1]), P_GNDM], BLK)
path([P_IO4, (60, P_IO4[1]), (60, 118), (720, 118), (720, P_DO[1]), P_DO], YEL)

# ---------------- 引脚高亮 ----------------
def ring(p, color, r=18, wd=5):
    d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], outline=color, width=wd)

ring(P_3V3, RED)
ring(P_GND, BLK)
ring(P_IO4, YEL)
ring(P_VCC, RED, 14, 4)
ring(P_GNDM, BLK, 14, 4)
ring(P_DO, YEL, 14, 4)

d.line([P_AO[0] - 12, P_AO[1] - 12, P_AO[0] + 12, P_AO[1] + 12], fill=(148, 163, 184), width=5)
d.line([P_AO[0] - 12, P_AO[1] + 12, P_AO[0] + 12, P_AO[1] - 12], fill=(148, 163, 184), width=5)

# ---------------- 文字 ----------------
def label(xy, text, color, size=26, bold=True, anchor="la"):
    d.text(xy, text, font=fnt(size, bold), fill=color, anchor=anchor)

label((bx + 250, by + board.height * BS + 36), "ESP32-S3 SuperMini", INK, 28, True, "ma")
label((mx + MW // 2, my + MH + 42), "LM393 比较器模块", INK, 28, True, "ma")
label((mx + MW // 2, my + MH + 74), "（为画线方便，模块图做了左右翻转；针脚从上到下仍是 AO → DO → GND → VCC）", SUB, 17, False, "ma")

label((632, P_3V3[1] - 34), "3V3", RED, 26, True, "mm")
label((632, P_GND[1] - 34), "GND", BLK, 26, True, "mm")
label((62, P_IO4[1] - 38), "GPIO 4", (161, 98, 7), 25, True, "mm")

label((686, P_VCC[1] + 9), "VCC", RED, 22, True, "ra")
label((686, P_GNDM[1] + 9), "GND", BLK, 22, True, "ra")
label((686, P_DO[1] + 9), "DO", (161, 98, 7), 22, True, "ra")
label((686, P_AO[1] + 8), "AO 不接", (148, 163, 184), 19, True, "ra")

# ---------------- 图例 ----------------
ly = 872
d.line([110, ly - 36, 1690, ly - 36], fill=(226, 232, 240), width=2)
label((110, ly + 2), "图例", INK, 22, True, "lm")
items = [(RED, "3V3 供电"), (BLK, "GND 地"), (YEL, "DO 数字信号"), (GRN, "探头线（下一步）")]
x = 210
for col, txt in items:
    d.rounded_rectangle([x, ly - 11, x + 28, ly + 17], 7, fill=col)
    label((x + 40, ly + 3), txt, SUB, 20, False, "lm")
    x += 260

canvas.save("wiring_photo.png")
print("saved", canvas.size, "mod", (MW, MH))

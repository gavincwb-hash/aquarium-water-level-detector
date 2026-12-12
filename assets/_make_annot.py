from PIL import Image, ImageDraw, ImageFont

F  = "C:/Windows/Fonts/msyh.ttc"
FB = "C:/Windows/Fonts/msyhbd.ttc"
def fnt(sz, bold=False):
    return ImageFont.truetype(FB if bold else F, sz)

INK = (15, 23, 42)
SUB = (71, 85, 105)
RED = (220, 38, 38)
BLK = (31, 41, 55)
YEL = (200, 148, 6)
GRY = (148, 163, 184)

# ============ 1. 模块引脚标注图 ============
m = Image.open("lm393_clean.png").convert("RGB")
W, H = 1240, 470
cv = Image.new("RGB", (W, H), "white")
d = ImageDraw.Draw(cv)
mx, my = 130, 70
cv.paste(m, (mx, my))

pins = [(65, "AO", GRY, "悬空不接"), (111, "DO", YEL, "数字输出"), (154, "GND", BLK, "接地"), (201, "VCC", RED, "3.3V 供电")]
px = mx + 801
for y, name, col, note in pins:
    cy = my + y
    d.ellipse([px - 15, cy - 15, px + 15, cy + 15], outline=col, width=4)
    d.line([px + 16, cy, px + 44, cy], fill=col, width=3)
    d.text((px + 54, cy), name, font=fnt(24, True), fill=col, anchor="lm")
    d.text((px + 130, cy), note, font=fnt(18), fill=SUB, anchor="lm")

d.text((112, my + 132), "探头接口", font=fnt(22, True), fill=(22, 101, 52), anchor="rm")
d.text((112, my + 160), "不分正负", font=fnt(17), fill=SUB, anchor="rm")

d.text((mx + 320, my + m.height + 40), "LM393 比较器模块（实物照片）", font=fnt(26, True), fill=INK, anchor="ma")
d.text((mx + 320, my + m.height + 76), "蓝色旋钮 = 阈值电位器　PWR = 电源灯　OUT = 状态灯", font=fnt(18), fill=SUB, anchor="ma")
cv.save("lm393_annot.png")
print("lm393_annot", cv.size)

# ============ 2. 板卡引脚标注图 ============
b = Image.open("board_front.png").convert("RGB")
BS = 520 / b.width
b = b.resize((520, int(b.height * BS)), Image.LANCZOS)
W2, H2 = 900, 830
cv2 = Image.new("RGB", (W2, H2), "white")
d2 = ImageDraw.Draw(cv2)
bx, by = 60, 40
cv2.paste(b, (bx, by))

def bp(x, y):
    return (bx + x * BS, by + y * BS)

marks = [(454, 236, "3V3", RED, "接模块 VCC"), (454, 173, "GND", BLK, "接模块 GND"), (64, 403, "4", YEL, "接模块 DO")]
for x, y, name, col, note in marks:
    p = bp(x, y)
    d2.ellipse([p[0] - 20, p[1] - 20, p[0] + 20, p[1] + 20], outline=col, width=5)
    # 引线到右侧
    if p[0] > bx + 260:
        d2.line([p[0] + 22, p[1], p[0] + 78, p[1]], fill=col, width=3)
        d2.text((p[0] + 88, p[1]), name, font=fnt(26, True), fill=col, anchor="lm")
        d2.text((p[0] + 88, p[1] + 30), note, font=fnt(17), fill=SUB, anchor="lm")
    else:
        d2.line([p[0] - 22, p[1], p[0] - 40, p[1]], fill=col, width=3)
        d2.text((p[0] - 48, p[1]), name, font=fnt(26, True), fill=col, anchor="rm")
        d2.text((p[0] - 48, p[1] + 30), note, font=fnt(17), fill=SUB, anchor="rm")

d2.text((bx + 260, by + b.height + 40), "ESP32-S3 SuperMini（正面，USB-C 朝上）", font=fnt(26, True), fill=INK, anchor="ma")
d2.text((bx + 260, by + b.height + 72), "左边一排：TX RX 1 2 3 4 5 6 7　　右边一排：5V GND 3V3 13 12 11 10 9 8", font=fnt(16), fill=SUB, anchor="ma")
cv2.save("board_annot.png")
print("board_annot", cv2.size)

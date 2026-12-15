# -*- coding: utf-8 -*-
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import os, math

ROOT = "D:/ESP_Project/voicestick_repo"
FONT_DIR = os.path.join(ROOT, "firmware", "boards", "shared", "ui_status", "fonts")
OUT_DIR = os.path.join(ROOT, "design", "ui-preview", "current")
os.makedirs(OUT_DIR, exist_ok=True)

S = 4  # render scale
W, H = 135, 240

BG = (10, 13, 12)
BOOT_BG = (5, 7, 6)
PANEL = (16, 21, 16)
GREEN = (211, 255, 112)
TEXT = (239, 245, 230)
MUTED = (127, 138, 117)
DIM = (109, 120, 101)
ERROR = (255, 106, 77)

FONT12 = ImageFont.truetype(os.path.join(FONT_DIR, "BarlowCondensed-SemiBold.ttf"), 12 * S)
FONT20 = ImageFont.truetype(os.path.join(FONT_DIR, "BarlowCondensed-SemiBold.ttf"), 20 * S)
FONT24 = ImageFont.truetype(os.path.join(FONT_DIR, "BarlowCondensed-SemiBold.ttf"), 24 * S)
FONT56 = ImageFont.truetype(os.path.join(FONT_DIR, "BarlowCondensed-ExtraBold.ttf"), 56 * S)
CJK = "C:/Windows/Fonts/msyh.ttc"
CJK_BOLD = "C:/Windows/Fonts/msyhbd.ttc"

def sc(v): return int(round(v * S))
def mix(fg, bg, a):
    return tuple(int(fg[i] * a + bg[i] * (1 - a)) for i in range(3))

def new_canvas(bg=BG):
    return Image.new("RGB", (W * S, H * S), bg)

def draw_text(draw, xy, text, font, fill, anchor="lt", tracking=0, spacing=0):
    x, y = xy
    lines = text.split("\n")
    line_h = font.size * 1.17 + sc(spacing)
    if len(lines) > 1:
        total_h = line_h * (len(lines) - 1)
        if "b" in anchor:
            start_y = y * S - total_h
        else:
            start_y = y * S
        for i, line in enumerate(lines):
            draw_text(draw, (x, start_y / S + i * line_h / S), line, font, fill, anchor=anchor.replace("b", "t") if "b" in anchor else anchor, tracking=tracking)
        return
    if tracking == 0:
        draw.text((sc(x), sc(y)), text, font=font, fill=fill, anchor=anchor)
        return
    widths = [draw.textlength(ch, font=font) for ch in text]
    total = sum(widths) + tracking * S * (len(text) - 1)
    xx = x * S - total / 2 if "m" in anchor else x * S
    for ch, w in zip(text, widths):
        draw.text((xx, y * S), ch, font=font, fill=fill, anchor="lt")
        xx += w + tracking * S

def draw_topbar(img, draw, name="VS-FC30", pct="76%"):
    draw.rectangle([0, 0, W * S, sc(21)], fill=BG)
    bx, by, bw, bh = 83, 7, 16, 8
    draw.rounded_rectangle([sc(bx), sc(by), sc(bx + bw), sc(by + bh)], radius=sc(1),
                           outline=mix(GREEN, BG, 0.70), width=max(1, sc(1)))
    draw.rounded_rectangle([sc(bx + 1), sc(by + 1), sc(bx + 1 + 12), sc(by + 1 + 5)], radius=sc(0.5),
                           fill=GREEN)
    draw.rounded_rectangle([sc(bx + bw), sc(by + 2), sc(bx + bw + 2), sc(by + 6)], radius=sc(0.5),
                           fill=mix(GREEN, BG, 0.70))
    cx, cy = 10, 11
    draw.ellipse([sc(cx - 2), sc(cy - 2), sc(cx + 2), sc(cy + 2)], fill=GREEN)
    draw.text((sc(16), sc(4)), name, font=FONT12, fill=TEXT, anchor="lt")
    draw.text((sc(131), sc(4)), pct, font=FONT12, fill=MUTED, anchor="rt")
    draw.line([(0, sc(21)), (W * S, sc(21))], fill=mix(GREEN, BG, 20 / 255), width=max(1, sc(0.5)))

def draw_orbit(img, draw, state):
    cx, cy = 67.5, 112.0
    glow = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    col = ERROR if state == "error" else GREEN
    r = 11
    gd.ellipse([sc(cx - r), sc(cy - r), sc(cx + r), sc(cy + r)], fill=col + (48,))
    glow = glow.filter(ImageFilter.GaussianBlur(sc(6)))
    img.alpha_composite(glow)
    draw.line([(sc(15.5), sc(cy)), (sc(119.5), sc(cy))], fill=mix(GREEN, BG, 18 / 255), width=max(1, sc(0.5)))
    draw.line([(sc(cx), sc(60)), (sc(cx), sc(164))], fill=mix(GREEN, BG, 18 / 255), width=max(1, sc(0.5)))
    draw.ellipse([sc(cx - 52), sc(cy - 52), sc(cx + 52), sc(cy + 52)],
                 outline=mix(GREEN, BG, 56 / 255), width=max(1, sc(1)))
    for i in range(28):
        a = 2 * math.pi * i / 28
        dx = cx + 33 * math.cos(a)
        dy = cy + 33 * math.sin(a)
        draw.ellipse([sc(dx - 1), sc(dy - 1), sc(dx + 1), sc(dy + 1)], fill=mix(GREEN, BG, 0.70))
    draw.ellipse([sc(cx - 18), sc(cy - 18), sc(cx + 18), sc(cy + 18)],
                 outline=mix(GREEN, BG, 30 / 255), width=max(1, sc(1)))
    draw.ellipse([sc(cx - 3.5), sc(cy - 3.5), sc(cx + 3.5), sc(cy + 3.5)], fill=col)
    if state == "listening":
        heights = [6, 9, 12, 15, 18, 12, 9, 6, 3, 6, 9, 12, 15, 12, 9, 6, 3]
        for i, h in enumerate(heights):
            bx = cx + (i - 8) * 3
            draw.rounded_rectangle([sc(bx - 1), sc(cy - h / 2), sc(bx + 1), sc(cy + h / 2)],
                                   radius=max(1, sc(1)), fill=GREEN)

def draw_status(draw, state, status, sub="", hint=""):
    status_color = ERROR if state == "error" else TEXT
    status_y = 128 if state == "confirm" else 166
    font = FONT20 if len(status) > 10 else FONT24
    draw_text(draw, (67.5, status_y), status, font, status_color, anchor="mt")
    if state == "confirm":
        draw_text(draw, (67.5, 218), hint, FONT12, MUTED, anchor="mt")
    else:
        if sub:
            draw_text(draw, (67.5, 190), sub, FONT12, MUTED, anchor="mt")
        if hint:
            draw_text(draw, (67.5, 234), hint, FONT12, MUTED, anchor="mb")

def draw_panel(draw, text):
    x, y, w, h = 13.5, 40, 108, 78
    draw.rounded_rectangle([sc(x), sc(y), sc(x + w), sc(y + h)], radius=sc(2),
                           fill=PANEL, outline=mix(GREEN, BG, 90 / 255), width=max(1, sc(1)))
    draw_text(draw, (x + w / 2, y + 5), "DRAFT / CONFIRM", FONT12, MUTED, anchor="mt")
    lines = text.split("\n")
    yy = y + 22
    for line in lines:
        draw_text(draw, (x + w / 2, yy), line, FONT12, TEXT, anchor="mt")
        yy += 15
    for i in range(5):
        bx = x + 8 + i * 19
        draw.rectangle([sc(bx), sc(y + h - 9), sc(bx + 14), sc(y + h - 7)], fill=GREEN)

def draw_screen(state):
    img = new_canvas(BOOT_BG if state == "boot" else BG).convert("RGBA")
    draw = ImageDraw.Draw(img)
    if state == "boot":
        scan_y = 108
        draw.rectangle([0, sc(scan_y), W * S, sc(scan_y + 0.8)], fill=mix(GREEN, BOOT_BG, 0.6))
        lw = 118
        draw.rectangle([sc((W - lw) / 2), sc(120), sc((W + lw) / 2), sc(122)], fill=GREEN)
        draw_text(draw, (67.5, 54), "VS", FONT56, TEXT, anchor="mt")
        draw_text(draw, (67.5, 138), "VOICE / SIGNAL", FONT12, GREEN, anchor="mt", tracking=2)
        draw_text(draw, (67.5, 158), "A SMALL MACHINE\nFOR SPEAKING", FONT12, DIM, anchor="mt", spacing=2)
        return img.convert("RGB")
    draw_topbar(img, draw)
    draw_orbit(img, draw, state)
    if state == "idle":
        draw_status(draw, state, "READY", hint="HOLD MAIN TO SPEAK")
    elif state == "pairing":
        draw_status(draw, state, "PAIRING", sub="VS-FC30 / BLE", hint="SELECT ON DESKTOP")
    elif state == "listening":
        draw_status(draw, state, "LISTENING", sub="00:04", hint="RELEASE TO SEND")
    elif state == "processing":
        draw_status(draw, state, "PROCESSING", sub="", hint="ASR / EDGE")
    elif state == "error":
        draw_status(draw, state, "NO SIGNAL", sub="ERR / 01", hint="ERR / TRY AGAIN")
    elif state == "confirm":
        draw.rectangle([0, sc(22), W * S, H * S], fill=BG)
        draw_panel(draw, "Submit and push.")
        draw_status(draw, state, "CONFIRM", hint="MAIN = PASTE\nSIDE = CANCEL")
    return img.convert("RGB")

states = [
    ("boot", "BOOT", "开机 / 2.8 秒动画 + 音效"),
    ("idle", "READY", "待机 / 呼吸准星"),
    ("pairing", "PAIRING", "配对 / 等桌面端确认"),
    ("listening", "LISTENING", "按住说话 / 实时波形"),
    ("processing", "PROCESSING", "松手识别 / ASR"),
    ("confirm", "CONFIRM", "确认 / 主键粘贴"),
    ("error", "NO SIGNAL", "错误 / 重试"),
]
imgs = {s: draw_screen(s) for s, _, _ in states}
for s, _, _ in states:
    imgs[s].save(os.path.join(OUT_DIR, f"current-{s}.png"))

CELL_W, CELL_H = 540, 960
PAD_X, PAD_Y = 42, 42
LABEL_H = 70
COLS, ROWS = 4, 2
canvas_w = PAD_X * 2 + COLS * CELL_W + (COLS - 1) * 28
canvas_h = 150 + PAD_Y * 2 + ROWS * (CELL_H + LABEL_H + 28)
sheet = Image.new("RGB", (canvas_w, canvas_h), (7, 9, 8))
sd = ImageDraw.Draw(sheet)
F_TITLE = ImageFont.truetype(os.path.join(FONT_DIR, "BarlowCondensed-ExtraBold.ttf"), 58)
F_SUB = ImageFont.truetype(CJK, 22)
F_LABEL = ImageFont.truetype(os.path.join(FONT_DIR, "BarlowCondensed-SemiBold.ttf"), 22)
F_NOTE = ImageFont.truetype(os.path.join(FONT_DIR, "BarlowCondensed-SemiBold.ttf"), 18)
F_NOTE_CN = ImageFont.truetype(CJK, 17)
sd.text((PAD_X, 34), "VOICESTICK / SIGNAL INSTRUMENT", font=F_TITLE, fill=TEXT, anchor="lt")
sd.text((PAD_X, 102), "135 × 240 · 固件实机布局 1:1 预览 · 纯 LVGL 绘制 · 非实机拍摄", font=F_SUB, fill=MUTED, anchor="lt")
sd.line([(PAD_X, 20), (canvas_w - PAD_X, 20)], fill=mix(GREEN, (7,9,8), 0.5), width=2)

for idx, (s, en, cn) in enumerate(states):
    row, col = divmod(idx, COLS)
    x = PAD_X + col * (CELL_W + 28)
    y = 150 + PAD_Y + row * (CELL_H + LABEL_H + 28)
    im = imgs[s].resize((CELL_W, CELL_H), Image.Resampling.LANCZOS)
    mask = Image.new("L", (CELL_W, CELL_H), 0)
    md = ImageDraw.Draw(mask)
    md.rounded_rectangle([0, 0, CELL_W - 1, CELL_H - 1], radius=18, fill=255)
    sheet.paste(im, (x, y), mask)
    sd.rounded_rectangle([x, y, x + CELL_W - 1, y + CELL_H - 1], radius=18,
                         outline=(40, 46, 38), width=2)
    sd.text((x, y + CELL_H + 14), f"0{idx+1}", font=F_NOTE, fill=GREEN, anchor="lt")
    sd.text((x + 44, y + CELL_H + 8), en, font=F_LABEL, fill=TEXT, anchor="lt")
    sd.text((x, y + CELL_H + 40), cn, font=F_NOTE_CN, fill=MUTED, anchor="lt")

legend_x = PAD_X + 3 * (CELL_W + 28)
legend_y = 150 + PAD_Y + 1 * (CELL_H + LABEL_H + 28)
sd.rounded_rectangle([legend_x, legend_y, legend_x + CELL_W, legend_y + CELL_H], radius=18,
                     fill=(12, 16, 12), outline=(40, 46, 38), width=2)
lx, ly = legend_x + 34, legend_y + 34
sd.text((lx, ly), "SPEC", font=F_LABEL, fill=GREEN, anchor="lt")
spec = [
    ("DISPLAY", "135 × 240  ST7789"),
    ("ORBIT", "Ø104 / Ø70·28 点 / Ø36"),
    ("WAVE", "17 条 2 px 波形"),
    ("TYPE", "Barlow Condensed"),
    ("BOOT", "2.8 s 动画 + 0.9 s 音效"),
    ("STATES", "7 场景 / 12 个公开 API"),
]
yy = ly + 48
for k, v in spec:
    sd.text((lx, yy), k, font=F_NOTE, fill=MUTED, anchor="lt")
    sd.text((lx + 120, yy), v, font=F_NOTE_CN, fill=TEXT, anchor="lt")
    yy += 38
yy += 12
sd.text((lx, yy), "PALETTE", font=F_NOTE, fill=MUTED, anchor="lt")
sw = 36
for i, c in enumerate([(10,13,12),(16,21,16),(211,255,112),(239,245,230)]):
    sd.rounded_rectangle([lx + 120 + i*(sw+8), yy-4, lx + 120 + i*(sw+8) + sw, yy + 32], radius=4, fill=c, outline=(50,56,48))
yy += 58
sd.text((lx, yy), "GREEN #D3FF70  /  BG #0A0D0C", font=F_NOTE, fill=MUTED, anchor="lt")

out = os.path.join(OUT_DIR, "current-ui-sheet.png")
sheet.save(out, quality=95)
print(out, sheet.size)

def smooth(x):
    x = max(0.0, min(1.0, x))
    return 1 - (1 - x) ** 3

def draw_boot_frame(t):
    img = Image.new("RGB", (W * S, H * S), BOOT_BG)
    layer = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    # scan line
    if t < 0.45:
        p = t / 0.45
        scan_y = p * 108
        alpha = int(255 * 0.6 * p)
    else:
        p = min(1.0, (t - 0.45) / 2.05)
        scan_y = 108 + p * 132
        alpha = int(255 * 0.6 * max(0.0, 1.0 - max(0.0, (t - 2.2)) / 0.3))
    if alpha > 0:
        d.rectangle([0, sc(scan_y), W * S, sc(scan_y + 0.8)], fill=GREEN + (alpha,))
    # center line
    if t >= 0.12:
        p = smooth((t - 0.12) / 0.68)
        lw = 118 * p
        d.rectangle([sc((W - lw) / 2), sc(120), sc((W + lw) / 2), sc(122)], fill=GREEN + (255,))
    # VS mark
    if t >= 0.22:
        p = smooth((t - 0.22) / 0.83)
        size = int(56 * S * (0.92 + 0.08 * p))
        f = ImageFont.truetype(os.path.join(FONT_DIR, "BarlowCondensed-ExtraBold.ttf"), size)
        d.text((sc(67.5), sc(82)), "VS", font=f, fill=TEXT + (int(255 * p),), anchor="mm")
    # name
    if t >= 0.65:
        p = smooth((t - 0.65) / 0.55)
        draw_text(d, (67.5, 145), "VOICE / SIGNAL", FONT12, GREEN + (int(255 * p),), anchor="mm", tracking=2)
    # sub
    if t >= 0.85:
        p = smooth((t - 0.85) / 0.50)
        draw_text(d, (67.5, 172), "A SMALL MACHINE\nFOR SPEAKING", FONT12, DIM + (int(255 * p),), anchor="mm", spacing=2)
    img = Image.alpha_composite(img.convert("RGBA"), layer).convert("RGB")
    if t > 2.5:
        f = max(0.0, 1.0 - (t - 2.5) / 0.3)
        img = Image.blend(Image.new("RGB", img.size, BOOT_BG), img, f)
    return img

frames = []
for i in range(36):
    frames.append(draw_boot_frame(i * 0.08).resize((270, 480), Image.Resampling.LANCZOS))
gif = os.path.join(OUT_DIR, "current-boot.gif")
frames[0].save(gif, save_all=True, append_images=frames[1:], duration=80, loop=0, optimize=True)
print(gif, os.path.getsize(gif))

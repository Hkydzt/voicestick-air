# -*- coding: utf-8 -*-
"""Render the selected Chinese UI direction A ("宋体典雅 / Signal Instrument 中文版").

Outputs (all under design/ui-preview/chinese/):
  zh-a-sheet.png            135 x 240 contact sheet, 7 states
  zh-a-sheet-<state>.png    one 135 x 240 screen per state
  zh-a-compact.png          128 x 128 contact sheet, 7 states
  zh-a-compact-<state>.png  one 128 x 128 screen per state
  zh-a-motion-sheet.png     pairing 3 frames + listening 3 frames
  zh-a-motion-<state>-<n>.png individual motion frames

The desktop preview is illustrative: most coordinates come from the firmware
layout tokens in firmware/boards/shared/ui_status/ui_status.c.  Pairing rings
and the 4..24 px listening waveform exist in firmware too, but their exact
min/max diameters and timing may differ; see design/design.md section 9.2 for
the precise-vs-illustrative mapping.
"""
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import os
import math

ROOT = "D:/ESP_Project/voicestick_repo"
FONT_DIR = os.path.join(ROOT, "firmware", "boards", "shared", "ui_status", "fonts")
LOCAL_FONT_DIR = os.path.join(ROOT, "design", "ui-preview", "fonts")
OUT_DIR = os.path.join(ROOT, "design", "ui-preview", "chinese")
os.makedirs(OUT_DIR, exist_ok=True)

S = 4  # supersampling factor; all design values below are in real screen pixels

BG = (10, 13, 12)
BOOT_BG = (5, 7, 6)
PANEL = (16, 21, 16)
GREEN = (211, 255, 112)
TEXT = (239, 245, 230)
MUTED = (127, 138, 117)
DIM = (109, 120, 101)
ERROR = (255, 106, 77)

# Shared geometry.  "full" = StickS3 135x240, "compact" = Magiclick 2P5 128x128.
FULL = dict(
    w=135, h=240, cx=67.5, cy=112.0,
    orbit_d=104, mid_d=70, inner_d=36, core_d=7, top_h=22,
    status_y=166, sub_y=195, hint_y=234, hint_confirm_y=232,
    panel_y=40, panel_h=78, status_confirm_y=130,
    ripple_from=18, ripple_to=104, wave_min=4, wave_max=24,
)
COMPACT = dict(
    w=128, h=128, cx=64.0, cy=54.0,
    orbit_d=74, mid_d=50, inner_d=26, core_d=7, top_h=16,
    status_y=85, sub_y=None, hint_y=126, hint_confirm_y=124,
    panel_y=8, panel_h=50, status_confirm_y=66,
    ripple_from=12, ripple_to=74, wave_min=3, wave_max=16,
)

BARLOW12 = os.path.join(FONT_DIR, "BarlowCondensed-SemiBold.ttf")
BARLOW56 = os.path.join(FONT_DIR, "BarlowCondensed-ExtraBold.ttf")
SERIF = os.path.join(LOCAL_FONT_DIR, "NotoSerifSC-Regular.ttf")
SERIF_SB = os.path.join(LOCAL_FONT_DIR, "NotoSerifSC-SemiBold.ttf")
SANS = os.path.join(
    ROOT, "firmware", "managed_components", "lvgl__lvgl", "tests", "src",
    "test_files", "fonts", "noto", "NotoSansSC-Regular.ttf",
)
# Desktop Chinese chrome (sheet titles / labels).  Microsoft YaHei keeps the
# contact-sheet annotations readable and, unlike a partial CJK subset, never
# shows tofu boxes.
MSYH = "C:/Windows/Fonts/msyh.ttc"
MSYH_BD = "C:/Windows/Fonts/msyhbd.ttc"

_FONT_CACHE = {}


def sc(v):
    return int(round(v * S))


def mix(fg, bg, a):
    return tuple(int(fg[i] * a + bg[i] * (1 - a)) for i in range(3))


def font(path, px):
    key = (path, int(px))
    if key not in _FONT_CACHE:
        _FONT_CACHE[key] = ImageFont.truetype(path, int(px * S))
    return _FONT_CACHE[key]


def cjk(px, bold=False):
    path = MSYH_BD if bold and os.path.exists(MSYH_BD) else MSYH
    if not os.path.exists(path):
        path = SANS
    return ImageFont.truetype(path, int(px))


def text(draw, xy, s, f, fill, anchor="lt", spacing=0):
    """Draw single- or multi-line text.

    Important: the old helper treated the "m" of "mt" as vertical centering and
    moved multi-line blocks up by half their height.  That is what made the
    confirm-panel body overlap its header.  Here the first anchor character is
    horizontal and the second is vertical, so "mt" always means middle/top.
    """
    lines = s.split("\n")
    if len(lines) == 1:
        draw.text((sc(xy[0]), sc(xy[1])), s, font=f, fill=fill, anchor=anchor)
        return
    ascent, descent = f.getmetrics()
    line_h = ascent + descent + sc(spacing)
    x = xy[0] * S
    y = xy[1] * S
    total_h = line_h * len(lines) - sc(spacing)
    h_anchor = anchor[0] if anchor else "l"
    v_anchor = anchor[1] if len(anchor) > 1 else "t"
    if v_anchor == "b":
        y -= total_h
    elif v_anchor == "m":
        y -= total_h / 2
    for line in lines:
        draw.text((x, y), line, font=f, fill=fill, anchor=h_anchor + "t")
        y += line_h


def draw_tracked(draw, xy, s, f, fill, tracking=0, anchor="mt"):
    """Single-line text with explicit letter spacing (design pixels)."""
    widths = [draw.textlength(ch, font=f) for ch in s]
    total = sum(widths) + tracking * S * max(0, len(s) - 1)
    x = xy[0] * S
    if anchor[0] == "m":
        x -= total / 2
    elif anchor[0] == "r":
        x -= total
    y = xy[1] * S
    for i, ch in enumerate(s):
        draw.text((x, y), ch, font=f, fill=fill, anchor="lt")
        x += widths[i] + (tracking * S if i < len(s) - 1 else 0)


def new_canvas(bg, w, h):
    return Image.new("RGB", (w * S, h * S), bg)


def draw_topbar(draw, w, compact=False):
    top_h = COMPACT["top_h"] if compact else FULL["top_h"]
    draw.rectangle([0, 0, w * S, sc(top_h - 1)], fill=BG)
    if compact:
        dot_x, dot_y = 8, top_h / 2
        name_x, name_y = 14, 1
        shell_w, shell_h = 14, 7
        shell_x = w - 45
        pct_x = w - 4
    else:
        dot_x, dot_y = 10, 11
        name_x, name_y = 16, 4
        shell_w, shell_h = 16, 8
        shell_x = 83
        pct_x = 131
    draw.ellipse([sc(dot_x - 2), sc(dot_y - 2), sc(dot_x + 2), sc(dot_y + 2)], fill=GREEN)
    draw.text((sc(name_x), sc(name_y)), "VS-FC30", font=font(BARLOW12, 12), fill=TEXT, anchor="lt")
    shell_y = (top_h - shell_h) / 2
    draw.rounded_rectangle(
        [sc(shell_x), sc(shell_y), sc(shell_x + shell_w), sc(shell_y + shell_h)],
        radius=sc(1), outline=mix(GREEN, BG, 0.70), width=max(1, sc(1)),
    )
    draw.rounded_rectangle(
        [sc(shell_x + 1), sc(shell_y + 1), sc(shell_x + 1 + max(2, shell_w - 4)), sc(shell_y + 1 + max(1, shell_h - 3))],
        radius=sc(0.5), fill=GREEN,
    )
    draw.rounded_rectangle(
        [sc(shell_x + shell_w), sc(shell_y + 2), sc(shell_x + shell_w + 2), sc(shell_y + shell_h - 2)],
        radius=sc(0.5), fill=mix(GREEN, BG, 0.70),
    )
    draw.text((sc(pct_x), sc(name_y)), "76%", font=font(BARLOW12, 12), fill=MUTED, anchor="rt")
    draw.line([(0, sc(top_h - 1)), (w * S, sc(top_h - 1))], fill=mix(GREEN, BG, 20 / 255), width=max(1, sc(0.5)))


def draw_ripple_rings(img, cx, cy, L, phase):
    """Three outward rings, diameter ripple_from -> ripple_to, fading out."""
    for k in range(3):
        p = (phase + k / 3.0) % 1.0
        d = L["ripple_from"] + (L["ripple_to"] - L["ripple_from"]) * p
        alpha = 0.55 * (1.0 - p) ** 1.15
        if alpha <= 0.015:
            continue
        layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
        ld = ImageDraw.Draw(layer)
        ld.ellipse(
            [sc(cx - d / 2), sc(cy - d / 2), sc(cx + d / 2), sc(cy + d / 2)],
            outline=GREEN + (int(255 * alpha),), width=max(2, sc(2)),
        )
        img.alpha_composite(layer)


def wave_heights(phase, min_h, max_h):
    """17-bar wave envelope; 4..24 px on the 135 screen, 3..16 px compact."""
    out = []
    for i in range(17):
        t = phase + i * 0.055
        e = 0.5 - 0.5 * math.cos(2 * math.pi * t)  # 0..1
        out.append(round(min_h + (max_h - min_h) * e))
    return out


def draw_orbit(img, draw, state, L, phase=0.18, wave_phase=0.0):
    cx, cy = L["cx"], L["cy"]
    col = ERROR if state == "error" else GREEN
    glow_r = 11 if L is FULL else 9
    glow = Image.new("RGBA", img.size, (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse([sc(cx - glow_r), sc(cy - glow_r), sc(cx + glow_r), sc(cy + glow_r)], fill=col + (48,))
    img.alpha_composite(glow.filter(ImageFilter.GaussianBlur(sc(6))))

    if state == "pairing":
        draw_ripple_rings(img, cx, cy, L, phase)

    if L is FULL:
        draw.line([(sc(15.5), sc(cy)), (sc(119.5), sc(cy))], fill=mix(GREEN, BG, 18 / 255), width=max(1, sc(0.5)))
        draw.line([(sc(cx), sc(60)), (sc(cx), sc(164))], fill=mix(GREEN, BG, 18 / 255), width=max(1, sc(0.5)))

    outer_r = L["orbit_d"] / 2
    draw.ellipse([sc(cx - outer_r), sc(cy - outer_r), sc(cx + outer_r), sc(cy + outer_r)],
                 outline=mix(GREEN, BG, 76 / 255), width=max(2, sc(2)))

    r = L["mid_d"] / 2 - 2
    for i in range(28):
        a = 2 * math.pi * i / 28
        dx, dy = cx + r * math.cos(a), cy + r * math.sin(a)
        draw.ellipse([sc(dx - 1.5), sc(dy - 1.5), sc(dx + 1.5), sc(dy + 1.5)], fill=mix(GREEN, BG, 0.80))

    inner_r = L["inner_d"] / 2
    draw.ellipse([sc(cx - inner_r), sc(cy - inner_r), sc(cx + inner_r), sc(cy + inner_r)],
                 outline=mix(GREEN, BG, 52 / 255), width=max(2, sc(2)))

    core_r = L["core_d"] / 2
    draw.ellipse([sc(cx - core_r), sc(cy - core_r), sc(cx + core_r), sc(cy + core_r)], fill=col)

    if state == "listening":
        heights = wave_heights(wave_phase, L["wave_min"], L["wave_max"])
        for i, hbar in enumerate(heights):
            bx = cx + (i - 8) * 3
            draw.rounded_rectangle(
                [sc(bx - 1), sc(cy - hbar / 2), sc(bx + 1), sc(cy + hbar / 2)],
                radius=max(1, sc(0.8)), fill=GREEN,
            )


def draw_status(draw, state, status, hint, L, fonts):
    color = ERROR if state == "error" else TEXT
    status_y = L["status_confirm_y"] if state == "confirm" else L["status_y"]
    tracking = 3 if len(status) <= 2 else 2
    draw_tracked(draw, (L["cx"], status_y), status, fonts["status"], color, tracking=tracking)
    if state == "confirm":
        text(draw, (L["cx"], L["hint_confirm_y"]), hint, fonts["hint"], MUTED, anchor="mb", spacing=2)
    else:
        text(draw, (L["cx"], L["hint_y"]), hint, fonts["hint"], MUTED, anchor="mb")


def draw_panel(draw, body, L, fonts):
    w = L["w"]
    pw = 108
    x, y, h = (w - pw) / 2, L["panel_y"], L["panel_h"]
    draw.rounded_rectangle(
        [sc(x), sc(y), sc(x + pw), sc(y + h)], radius=sc(2), fill=PANEL,
        outline=mix(GREEN, BG, 90 / 255), width=max(1, sc(1)),
    )
    # Header is its own line at the very top of the panel; the body starts below
    # it and must never be vertically centred over it.
    text(draw, (w / 2, y + (4 if L is COMPACT else 6)), "草稿 / 确认", fonts["panel_head"], MUTED, anchor="mt")
    body_y = y + (15 if L is COMPACT else 24)
    text(draw, (w / 2, body_y), body, fonts["panel"], TEXT, anchor="mt", spacing=0 if L is COMPACT else 2)
    for i in range(5):
        bx = x + 8 + i * 19
        draw.rectangle([sc(bx), sc(y + h - 9), sc(bx + 14), sc(y + h - 7)], fill=GREEN)


def draw_boot(img, draw, compact=False):
    L = COMPACT if compact else FULL
    w, h = L["w"], L["h"]
    scan_y = int(h * 0.45)
    draw.rectangle([0, sc(scan_y), w * S, sc(scan_y + 0.8)], fill=mix(GREEN, BOOT_BG, 0.6))
    lw = 90 if compact else 118
    line_y = h / 2
    draw.rectangle([sc((w - lw) / 2), sc(line_y), sc((w + lw) / 2), sc(line_y + 2)], fill=GREEN)
    draw.text((sc(w / 2), sc(line_y - (46 if compact else 66))), "VS", font=font(BARLOW56, 56), fill=TEXT, anchor="mt")
    text(draw, (w / 2, line_y + 18), "声 音 / 信 号", font(SERIF, 12), GREEN, anchor="mt")
    text(draw, (w / 2, line_y + 38), "让声音成为文字", font(SANS, 10), DIM, anchor="mt")


def font_pack(variant, compact=False):
    if variant == "A":
        status_px = 24
        return dict(
            status=font(SERIF, status_px),
            hint=font(SANS, 10),
            panel_head=font(SANS, 9),
            panel=font(SANS, 9),
        )
    return dict(
        status=font(SANS, 18 if compact else 22),
        hint=font(SANS, 10),
        panel_head=font(SANS, 9),
        panel=font(SANS, 9),
    )


def draw_screen(state, variant="A", compact=False, phase=0.18, wave_phase=0.0):
    L = COMPACT if compact else FULL
    w, h = L["w"], L["h"]
    fonts = font_pack(variant, compact)
    img = new_canvas(BOOT_BG if state == "boot" else BG, w, h).convert("RGBA")
    draw = ImageDraw.Draw(img)
    if state == "boot":
        draw_boot(img, draw, compact)
        return img.convert("RGB")

    if state == "confirm":
        # The compact confirm panel starts at y=8, i.e. above the 16 px top bar;
        # hide the top bar so the modal panel stays clean.
        if not compact:
            draw_topbar(draw, w, compact)
            draw.rectangle([0, sc(L["top_h"]), w * S, h * S], fill=BG)
        else:
            draw.rectangle([0, 0, w * S, h * S], fill=BG)
        body = "确认后粘贴到\n当前输入框" if not compact else "确认后粘贴\n到当前输入框"
        draw_panel(draw, body, L, fonts)
        draw_status(draw, state, "请确认", "主键 · 粘贴\n侧键 · 取消", L, fonts)
        return img.convert("RGB")

    draw_topbar(draw, w, compact)
    draw_orbit(img, draw, state, L, phase=phase, wave_phase=wave_phase)

    if state == "idle":
        draw_status(draw, state, "待命", "按住主键 · 说话", L, fonts)
    elif state == "pairing":
        draw_status(draw, state, "配对", "在桌面端选择设备", L, fonts)
        if L["sub_y"] is not None:
            text(draw, (w / 2, L["sub_y"]), "VS-FC30 · 蓝牙", fonts["hint"], MUTED, anchor="mt")
    elif state == "listening":
        if compact:
            draw_status(draw, state, "聆听", "00:04 / 松开", L, fonts)
        else:
            draw_status(draw, state, "聆听", "松开 · 发送", L, fonts)
            text(draw, (w / 2, L["sub_y"]), "00:04", font(BARLOW12, 12), GREEN, anchor="mt")
    elif state == "processing":
        draw_status(draw, state, "转写", "转写中", L, fonts)
        if L["sub_y"] is not None:
            text(draw, (w / 2, L["sub_y"]), "边缘识别", fonts["hint"], MUTED, anchor="mt")
    elif state == "error":
        draw_status(draw, state, "无信号", "连接中断 · 请重试", L, fonts)
        if L["sub_y"] is not None:
            text(draw, (w / 2, L["sub_y"]), "连接异常", fonts["hint"], MUTED, anchor="mt")
    return img.convert("RGB")


def make_sheet(variant, name, sub, compact=False):
    states = [
        ("boot", "开机", "2.8 秒动画 + 音效"),
        ("idle", "待命", "呼吸准星"),
        ("pairing", "配对", "三环扩散 / 等桌面端"),
        ("listening", "聆听", "17 条波形 4→24"),
        ("processing", "转写", "边缘识别"),
        ("confirm", "确认", "主键粘贴"),
        ("error", "无信号", "连接中断"),
    ]
    imgs = {s: draw_screen(s, variant, compact=compact) for s, _, _ in states}
    for s, _, _ in states:
        imgs[s].save(os.path.join(OUT_DIR, f"{name}-{s}.png"))

    cell_w, cell_h = (360, 360) if compact else (540, 960)
    pad_x, pad_y = 42, 42
    label_h = 62 if compact else 70
    cols, rows = 4, 2
    canvas_w = pad_x * 2 + cols * cell_w + (cols - 1) * 28
    canvas_h = 150 + pad_y * 2 + rows * (cell_h + label_h + 28)
    sheet = Image.new("RGB", (canvas_w, canvas_h), (7, 9, 8))
    sd = ImageDraw.Draw(sheet)
    f_title = ImageFont.truetype(BARLOW56, 58)
    f_sub = cjk(18)
    f_label = cjk(19)
    f_note = cjk(14)
    f_small = cjk(13)
    sd.text((pad_x, 34), "VOICESTICK / SIGNAL INSTRUMENT", font=f_title, fill=TEXT, anchor="lt")
    sd.text((pad_x, 102), sub, font=f_sub, fill=MUTED, anchor="lt")
    sd.line([(pad_x, 20), (canvas_w - pad_x, 20)], fill=mix(GREEN, (7, 9, 8), 0.5), width=2)

    for idx, (s, cn, note) in enumerate(states):
        row, col = divmod(idx, cols)
        x = pad_x + col * (cell_w + 28)
        y = 150 + pad_y + row * (cell_h + label_h + 28)
        im = imgs[s].resize((cell_w, cell_h), Image.Resampling.LANCZOS)
        mask = Image.new("L", (cell_w, cell_h), 0)
        md = ImageDraw.Draw(mask)
        md.rounded_rectangle([0, 0, cell_w - 1, cell_h - 1], radius=18, fill=255)
        sheet.paste(im, (x, y), mask)
        sd.rounded_rectangle([x, y, x + cell_w - 1, y + cell_h - 1], radius=18, outline=(40, 46, 38), width=2)
        sd.text((x, y + cell_h + 14), f"0{idx + 1}", font=f_note, fill=GREEN, anchor="lt")
        sd.text((x + 40, y + cell_h + 8), cn, font=f_label, fill=TEXT, anchor="lt")
        sd.text((x, y + cell_h + 40), note, font=f_small, fill=MUTED, anchor="lt")

    legend_x = pad_x + 3 * (cell_w + 28)
    legend_y = 150 + pad_y + 1 * (cell_h + label_h + 28)
    sd.rounded_rectangle([legend_x, legend_y, legend_x + cell_w, legend_y + cell_h], radius=18,
                         fill=(12, 16, 12), outline=(40, 46, 38), width=2)
    lx, ly = legend_x + 34, legend_y + 30
    sd.text((lx, ly), "SPEC", font=cjk(16), fill=GREEN, anchor="lt")
    if compact:
        spec = [
            ("DISPLAY", "128 × 128  紧凑布局"),
            ("ORBIT", "Ø74 / Ø50·28 点 / Ø26"),
            ("TYPE", "宋体 24 / 黑体 10·9"),
            ("PANEL", "108 × 50  ·  y=8"),
            ("WAVE", "17 条 · 3→16 px 错峰"),
            ("BOOT", "2.8 s 动画 · 90 px 线"),
            ("STATES", "7 场景 · 纯 LVGL 绘制"),
        ]
        yy = ly + 42
        for k, v in spec:
            sd.text((lx, yy), k, font=f_small, fill=MUTED, anchor="lt")
            sd.text((lx + 104, yy), v, font=f_small, fill=TEXT, anchor="lt")
            yy += 30
    else:
        spec = [
            ("DISPLAY", "135 × 240  ST7789"),
            ("ORBIT", "Ø104 / Ø70·28 点 / Ø36"),
            ("CORE", "核心 7 px · 柔光 10 px"),
            ("TYPE", "Noto Serif SC 24 / Sans 10·9"),
            ("WAVE", "17 条 · 4→24 px 错峰"),
            ("RIPPLE", "3 环 · 18→104 px 淡出"),
            ("BOOT", "2.8 s 动画 + 0.9 s 音效"),
            ("STATES", "7 场景 · 纯 LVGL 绘制"),
        ]
        yy = ly + 48
        for k, v in spec:
            sd.text((lx, yy), k, font=f_small, fill=MUTED, anchor="lt")
            sd.text((lx + 120, yy), v, font=f_small, fill=TEXT, anchor="lt")
            yy += 38
        yy += 12
        sd.text((lx, yy), "PALETTE", font=f_small, fill=MUTED, anchor="lt")
        sw = 36
        for i, c in enumerate([(10, 13, 12), (16, 21, 16), (211, 255, 112), (239, 245, 230)]):
            sd.rounded_rectangle([lx + 120 + i * (sw + 8), yy - 4, lx + 120 + i * (sw + 8) + sw, yy + 32],
                                 radius=4, fill=c, outline=(50, 56, 48))
        yy += 58
        sd.text((lx, yy), "GREEN #D3FF70  /  BG #0A0D0C", font=f_small, fill=MUTED, anchor="lt")

    out = os.path.join(OUT_DIR, f"{name}.png")
    sheet.save(out, quality=95)
    print(out, sheet.size)


def make_motion_sheet(variant="A"):
    rows = [
        ("pairing", "配对 · 波纹扩散 3 帧", [0.00, 0.33, 0.66]),
        ("listening", "聆听 · 波形起伏 3 帧", [0.00, 0.33, 0.66]),
    ]
    cell_w, cell_h = 405, 720
    pad = 40
    gap = 24
    top = 160
    canvas_w = pad * 2 + 3 * cell_w + 2 * gap
    canvas_h = top + 2 * (cell_h + 64) + pad
    sheet = Image.new("RGB", (canvas_w, canvas_h), (7, 9, 8))
    sd = ImageDraw.Draw(sheet)
    sd.text((pad, 28), "VOICESTICK / 动效关键帧", font=cjk(30), fill=TEXT, anchor="lt")
    sd.text((pad, 78), "方案 A · 配对波纹 18→104 px 淡出 · 聆听 17 条波形 4→24 px 错峰 · 135 × 240",
            font=cjk(15), fill=MUTED, anchor="lt")
    sd.line([(pad, 18), (canvas_w - pad, 18)], fill=mix(GREEN, (7, 9, 8), 0.5), width=2)
    for row, (state, title, phases) in enumerate(rows):
        y0 = top + row * (cell_h + 64)
        sd.text((pad, y0 - 32), title, font=cjk(17), fill=GREEN, anchor="lt")
        for col, phase in enumerate(phases):
            x = pad + col * (cell_w + gap)
            im = draw_screen(state, variant, phase=phase, wave_phase=phase).resize(
                (cell_w, cell_h), Image.Resampling.LANCZOS)
            mask = Image.new("L", (cell_w, cell_h), 0)
            md = ImageDraw.Draw(mask)
            md.rounded_rectangle([0, 0, cell_w - 1, cell_h - 1], radius=16, fill=255)
            sheet.paste(im, (x, y0), mask)
            sd.rounded_rectangle([x, y0, x + cell_w - 1, y0 + cell_h - 1], radius=16,
                                 outline=(40, 46, 38), width=2)
            sd.text((x + 8, y0 + cell_h + 8), f"帧 {col + 1} · 相位 {phase:.2f}", font=cjk(14),
                    fill=MUTED, anchor="lt")
            im.save(os.path.join(OUT_DIR, f"zh-a-motion-{state}-{col + 1}.png"))
    out = os.path.join(OUT_DIR, "zh-a-motion-sheet.png")
    sheet.save(out, quality=95)
    print(out, sheet.size)


make_sheet("A", "zh-a-sheet", "中文方案 A · 宋体典雅 / 135 × 240 · 纯 LVGL 绘制 · 非实机拍摄")
make_sheet("A", "zh-a-compact", "中文方案 A · 宋体典雅 / 128 × 128 紧凑布局 · 纯 LVGL 绘制 · 非实机拍摄", compact=True)
make_motion_sheet("A")

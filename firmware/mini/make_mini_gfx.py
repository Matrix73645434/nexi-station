"""Картинки для экрана мини-Nexi (OLED 128×64, одноцветный) → nexi_mini_gfx.h.

Цифры часов (0–9, «-», двоеточие) и звезда Nexi трёх размеров. Каждый пиксель либо горит, либо нет,
поэтому картинки чёрно-белые без полутонов: в LVGL это RGB565A8, цвет чёрный (на OLED — горящий пиксель),
форма — в альфе 0/255.

Запуск: python3 make_mini_gfx.py [шрифт.ttf] > nexi_mini_gfx.h
По умолчанию шрифт DejaVu Sans Condensed Bold.
"""
import math
import sys

from PIL import Image, ImageDraw, ImageFont

FONT = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf"
DIGIT_H = 20   # высота цифр часов
SS = 4         # рисуем крупнее и уменьшаем — так края ровнее


def digits():
    size = 10
    while True:
        f = ImageFont.truetype(FONT, size * SS)
        bb = f.getbbox("0123456789", anchor="ls")
        if (bb[3] - bb[1]) / SS >= DIGIT_H:
            break
        size += 1
    big = {}
    for ch in "0123456789-":
        im = Image.new("L", (size * SS * 2, size * SS * 2), 0)
        ImageDraw.Draw(im).text((size * SS // 2, size * SS * 3 // 2), ch, font=f, fill=255, anchor="ls")
        big[ch] = im
    top = min(big[c].getbbox()[1] for c in "0123456789")
    bot = max(big[c].getbbox()[3] for c in "0123456789")
    dw = max(big[c].getbbox()[2] - big[c].getbbox()[0] for c in "0123456789")
    out = {}
    for ch, im in big.items():
        bb = im.getbbox()
        x0 = bb[0] - (dw - (bb[2] - bb[0])) // 2   # все цифры одной ширины — часы не «прыгают»
        c = im.crop((x0, top, x0 + dw, bot))
        out[ch] = c.resize((round(c.size[0] / SS), DIGIT_H), Image.BOX)
    # двоеточие рисуем сами: две ровные точки 4×4
    col = Image.new("L", (4, DIGIT_H), 0)
    d = ImageDraw.Draw(col)
    d.rectangle((0, 4, 3, 7), fill=255)
    d.rectangle((0, 12, 3, 15), fill=255)
    out[":"] = col
    return out


def star(h, hole=False, p=3.3):
    """Четырёхлучевая звезда Nexi с вогнутыми краями (как логотип), вертикальные лучи длиннее."""
    w = round(h * 0.8)
    w += w % 2 == 0   # нечётная ширина — середина ровно в пикселе
    W, H = w * 8, h * 8
    im = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(im)
    cx, cy, a, b = W / 2, H / 2, W / 2 - 4, H / 2 - 4
    pts = []
    for i in range(720):
        t = 2 * math.pi * i / 720
        c, s = math.cos(t), math.sin(t)
        pts.append((cx + a * math.copysign(abs(c) ** p, c), cy + b * math.copysign(abs(s) ** p, s)))
    d.polygon(pts, fill=255)
    if hole:   # «неоновая» серединка
        r = H * 0.07
        d.polygon([(cx, cy - r), (cx + r * 0.8, cy), (cx, cy + r), (cx - r * 0.8, cy)], fill=0)
    small = im.resize((w, h), Image.BOX).point(lambda v: 255 if v > 90 else 0)
    return small.crop(small.getbbox())


def emit(name, im, th=100):
    w, h = im.size
    alpha = bytes(255 if v > th else 0 for v in im.convert("L").tobytes())
    data = bytes(w * h * 2) + alpha   # цвет — весь чёрный, форма — в альфе
    rows = []
    for i in range(0, len(data), 24):
        rows.append("    " + ", ".join(f"0x{x:02x}" for x in data[i:i + 24]) + ",")
    return (f"static const uint8_t {name}_map[] = {{\n" + "\n".join(rows) + "\n};\n"
            f"static const lv_image_dsc_t {name} = {{\n"
            f"    .header = {{.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565A8, .w = {w}, .h = {h}, .stride = {w * 2}}},\n"
            f"    .data_size = sizeof({name}_map),\n    .data = {name}_map,\n}};\n")


g = digits()
parts = ["// Сгенерировано firmware/mini/make_mini_gfx.py — цифры часов и звезда Nexi для OLED 128×64 мини-Nexi.",
         "#pragma once", "#include <lvgl.h>", ""]
for i in range(10):
    parts.append(emit(f"nexi_dig{i}", g[str(i)]))
parts.append(emit("nexi_dig_minus", g["-"]))
parts.append(emit("nexi_dig_colon", g[":"]))
parts.append("static const lv_image_dsc_t* const nexi_digits[10] = {"
             + ", ".join(f"&nexi_dig{i}" for i in range(10)) + "};\n")
parts.append(emit("nexi_star_big", star(39, hole=True)))   # часы без надписей — звезда крупно
parts.append(emit("nexi_star_mid", star(27)))              # снизу есть текст
parts.append(emit("nexi_star_small", star(21)))            # «дыхание» звезды, когда Nexi говорит
sys.stdout.write("\n".join(parts))

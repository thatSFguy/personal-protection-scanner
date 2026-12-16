#!/usr/bin/env python3
"""Crop the board photos and add numbered callouts with a legend panel.

    python3 docs/images/hardware/annotate.py <folder with the original IMG_*.jpg>

Writes board-original.jpg, board-modded.jpg and in-case.jpg next to this script.
Marker positions are in the full-resolution, upright photo (after EXIF rotation).
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont, ImageOps

SRC = sys.argv[1] if len(sys.argv) > 1 else "."
OUT = os.path.dirname(os.path.abspath(__file__))
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
FONT_B = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"

SURF = (25, 25, 25); TEXT = (239, 239, 239); MUTED = (156, 156, 156)
# Marker groups (each legend entry also says what it is, so color is never the only cue)
GPS = (51, 140, 237)      # blue: GPS wiring
POWER = (231, 102, 36)    # orange: power
FUTURE = (0, 168, 136)    # aqua: attachment points for a buzzer or vibration motor
INFO = (140, 148, 160)    # gray: landmarks

GROUP_NAMES = {GPS: "GPS", POWER: "Power", FUTURE: "Future buzzer / motor", INFO: "Landmark"}


def wrap(draw, text, font, width):
    words, lines, line = text.split(), [], ""
    for w in words:
        trial = (line + " " + w).strip()
        if draw.textlength(trial, font=font) <= width:
            line = trial
        else:
            lines.append(line)
            line = w
    if line:
        lines.append(line)
    return lines


def annotate(photo, crop, target_h, title, subtitle, marks, out_name, legend_w=560):
    im = ImageOps.exif_transpose(Image.open(os.path.join(SRC, photo))).convert("RGB")
    im = im.crop(crop)
    scale = target_h / im.height
    im = im.resize((round(im.width * scale), target_h), Image.LANCZOS)

    pad, head = 28, 92
    W = im.width + legend_w + pad * 3
    H = max(target_h, 0) + head + pad
    canvas = Image.new("RGB", (W, H), SURF)
    canvas.paste(im, (pad, head))
    d = ImageDraw.Draw(canvas)
    f_title = ImageFont.truetype(FONT_B, 30)
    f_sub = ImageFont.truetype(FONT, 18)
    f_num = ImageFont.truetype(FONT_B, 22)
    f_item = ImageFont.truetype(FONT_B, 19)
    f_body = ImageFont.truetype(FONT, 16)
    d.text((pad, 20), title, font=f_title, fill=TEXT)
    d.text((pad, 58), subtitle, font=f_sub, fill=MUTED)

    # Markers on the photo
    r = 19
    for i, (x, y, color, name, desc) in enumerate(marks, 1):
        cx = pad + (x - crop[0]) * scale
        cy = head + (y - crop[1]) * scale
        d.ellipse((cx - r - 3, cy - r - 3, cx + r + 3, cy + r + 3), fill=(255, 255, 255))
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=color)
        d.text((cx, cy + 1), str(i), font=f_num, fill=(255, 255, 255), anchor="mm")

    # Legend panel
    lx = pad * 2 + im.width
    ly = head
    for i, (x, y, color, name, desc) in enumerate(marks, 1):
        d.ellipse((lx, ly, lx + 30, ly + 30), fill=color)
        d.text((lx + 15, ly + 16), str(i), font=f_num, fill=(255, 255, 255), anchor="mm")
        d.text((lx + 42, ly + 4), name, font=f_item, fill=TEXT)
        tag = GROUP_NAMES[color]
        tw = d.textlength(tag, font=f_body)
        d.text((lx + legend_w - tw, ly + 6), tag, font=f_body, fill=color)
        ty = ly + 30
        for line in wrap(d, desc, f_body, legend_w - 42):
            d.text((lx + 42, ty), line, font=f_body, fill=MUTED)
            ty += 21
        ly = ty + 14
    if ly > H - pad:  # grow the canvas if the legend runs long
        grown = Image.new("RGB", (W, ly + pad), SURF)
        grown.paste(canvas, (0, 0))
        canvas = grown
    canvas.save(os.path.join(OUT, out_name), quality=86, optimize=True)
    print("wrote", out_name, canvas.size)


# ---- The stock board (no wiring), landscape photo ----
annotate(
    "IMG_20261216_152559_828.jpg", (0, 0, 3950, 2268), 640,
    "The board: 2.8\" ESP32-32E CYD (USB-C, resistive touch)",
    "Stock board, before wiring. Connector labels are printed beside each header.",
    [
        (1544, 95, FUTURE, "SPEAKER connector", "Driven by the onboard amplifier (the 8-pin chip beside it). Plug in a small speaker or passive buzzer: no soldering."),
        (2306, 105, GPS, "SPI header: IO23, IO19, IO18, IO27", "IO27 (CS) carries the ESP32 -> GPS line. IO23/19/18 are shared with the SD card: leave them alone."),
        (3032, 105, INFO, "Header: GND, IO35, 3.3V", "IO35 is input-only: fine as a GPS input (no soldering), but it can't drive a buzzer or motor. 3.3V and GND can power the GPS."),
        (1762, 1129, GPS, "RGB LED", "One of its pads is IO22, where the GPS TX wire is soldered on the modded board."),
        (1484, 2137, POWER, "UART header: RXD, TXD, GND, 5V", "USB serial (the log you see in the monitor). 5V is only live while USB is connected, so don't power anything that must run on battery from it."),
        (935, 2137, POWER, "BAT connector", "LiPo battery input."),
        (48, 1653, INFO, "BOOT button", "Short press turns the screen off and on."),
        (2218, 1855, INFO, "microSD slot", "Settings, lists, safe places and the log."),
    ],
    "board-original.jpg")

# ---- The modded board, portrait photo ----
annotate(
    "IMG_20261216_152459_907.jpg", (60, 420, 2268, 4032), 900,
    "Modded board: GPS wired in",
    "Portrait, as carried: the GPS antenna side is at the top.",
    [
        (444, 948, GPS, "GPS module", "u.FL lead to the patch antenna in the lid. The coin cell is its backup battery, for faster fixes after power-off."),
        (1105, 2020, GPS, "GPS TX -> ESP32 IO22 (yellow)", "Soldered to the RGB LED pad that is IO22; the firmware reads NMEA on IO22 at 9600 baud. That LED channel will flicker with GPS data."),
        (330, 1810, GPS, "GPS RX <- ESP32 IO27 (green)", "SPI header pin IO27 (CS). The firmware never sends to the GPS, so this wire is optional and IO27 is the best free pin for a motor."),
        (2018, 868, POWER, "Power switch", "Inline with the battery."),
        (1800, 2900, POWER, "Battery -> BAT connector", "Red/black from the LiPo, through the switch."),
        (160, 2330, FUTURE, "Future buzzer: SPEAKER", "Plug a small speaker or passive buzzer into this connector. Tones through the onboard amplifier are a planned firmware option."),
        (150, 1700, FUTURE, "Future vibration motor: IO27", "Free IO27 by removing the green wire, then drive a coin motor through a small transistor or MOSFET module (a GPIO can't supply its ~80 mA). Power the module from 3.3V/GND."),
    ],
    "board-modded.jpg", legend_w=620)

# ---- In the case ----
annotate(
    "IMG_20261216_152435_857.jpg", (0, 1150, 2268, 3900), 820,
    "In the case",
    "Battery over the back of the board; GPS antenna in the lid.",
    [
        (1814, 1653, GPS, "GPS patch antenna", "Mounted in the lid. Keep the antenna facing the sky when the device is carried."),
        (1734, 1391, GPS, "Antenna lead", "Thin coax to the module's u.FL connector."),
        (927, 2742, POWER, "LiPo battery", "Sits over the back of the board."),
        (242, 2258, INFO, "CYD board", "Screen faces out the other side of the case."),
    ],
    "in-case.jpg", legend_w=520)

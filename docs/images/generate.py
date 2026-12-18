#!/usr/bin/env python3
"""Generate the README diagrams: python3 docs/images/generate.py docs/images
Static SVG on a dark card, so they read in GitHub light and dark mode."""
import os, sys
from html import escape

OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)

# Chart surface and inks (reference palette, dark mode)
SURF = "#191919"; PANEL = "#242424"; PANEL2 = "#2f2f2f"; LINE = "#3a3a3a"
TEXT = "#efefef"; MUTED = "#9c9c9c"
# Categorical slots 1-3 (dark steps; validated all-pairs as a set)
S1 = "#338ced"; S2 = "#e76624"; S3 = "#00a888"
# Device UI status colors (state, always shown with a word)
OK = "#28be5a"; WARN = "#f5aa1e"; ALERT = "#e63232"; INFO = "#3c8ce6"
FONT = "-apple-system, BlinkMacSystemFont, 'Segoe UI', Helvetica, Arial, sans-serif"
MONO = "ui-monospace, SFMono-Regular, Menlo, Consolas, monospace"


def svg(w, h, body, title):
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" role="img" aria-label="{escape(title)}" font-family="{FONT}">
<title>{escape(title)}</title>
<defs>
  <marker id="arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse">
    <path d="M0,0 L10,5 L0,10 z" fill="{MUTED}"/>
  </marker>
</defs>
<rect width="{w}" height="{h}" rx="14" fill="{SURF}"/>
{body}
</svg>
'''


def text(x, y, s, size=14, fill=TEXT, weight=400, anchor="start", family=None, extra=""):
    fam = f' font-family="{family}"' if family else ""
    return f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" font-weight="{weight}" text-anchor="{anchor}"{fam}{extra}>{escape(s)}</text>'


def box(x, y, w, h, title, lines, accent=S1, fill=PANEL):
    out = [f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="{fill}" stroke="{LINE}"/>',
           f'<rect x="{x}" y="{y + 12}" width="4" height="{h - 24}" rx="2" fill="{accent}"/>',
           text(x + 16, y + 26, title, 15, TEXT, 600)]
    for i, l in enumerate(lines):
        out.append(text(x + 16, y + 48 + i * 18, l, 12.5, MUTED))
    return "\n".join(out)


def arrow(x1, y1, x2, y2, label=None, dashed=False):
    dash = ' stroke-dasharray="5 4"' if dashed else ""
    s = f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{MUTED}" stroke-width="1.6" marker-end="url(#arrow)"{dash}/>'
    if label:
        s += text((x1 + x2) / 2, (y1 + y2) / 2 - 6, label, 11, MUTED, anchor="middle")
    return s


def path_arrow(d, dashed=False):
    dash = ' stroke-dasharray="5 4"' if dashed else ""
    return f'<path d="{d}" fill="none" stroke="{MUTED}" stroke-width="1.6" marker-end="url(#arrow)"{dash}/>'


# ---------------------------------------------------------------- architecture
def architecture():
    W, H = 960, 500
    b = [text(30, 42, "How the scanner works", 22, TEXT, 700),
         text(30, 66, "Radios and GPS feed one device table; every sighting updates places, time nearby and a threat score.", 13.5, MUTED)]
    y1, y2, y3, bh = 100, 225, 350, 104
    # inputs
    b.append(text(30, 92, "INPUTS", 11, MUTED, 700))
    b.append(box(30, y1, 190, bh, "WiFi radio", ["Promiscuous mode:", "access point beacons", "hops ch 1-13 every 0.5 s"], S1))
    b.append(box(30, y2, 190, bh, "Bluetooth LE", ["Active scan every 5 s", "name, RSSI, manufacturer", "data, service UUIDs"], S1))
    b.append(box(30, y3, 190, bh, "GPS module", ["NMEA at 9600 baud", "position, satellites, time"], S1))
    # core
    b.append(text(260, 92, "ON THE ESP32", 11, MUTED, 700))
    b.append(box(260, y1, 215, bh, "scanner", ["Ring buffer from the radio", "task, BLE scan state", "machine, ignore list"], S2))
    b.append(box(260, y2, 215, bh, "signatures", ["Find My away from owner", "Tile, Samsung Find", "(public Bluetooth SIG IDs)"], S2))
    b.append(box(260, y3, 215, bh, "position + safe places", ["Places from your movement", "SixCell cell for the log", "Safe: GPS circle or WiFi"], S2))
    b.append(box(520, y1, 200, bh + 125, "tracker", ["One record per device:", "places it was seen in", "time near you (dwell)", "signature match", "", "Threat score 0-100 =", "places + dwell + signature"], S3))
    b.append(box(520, y3, 200, bh, "alerts", ["Flagged, Following, Tracker", "queue; Dismiss, Watch,", "Ignore or Flag"], S3))
    # outputs
    b.append(text(765, 92, "OUTPUTS", 11, MUTED, 700))
    b.append(box(765, y1, 170, 150, "Touch screen", ["Home, Devices, Detail,", "Alert, Lists, Settings", "portrait or landscape", "BOOT: screen on/off"], INFO))
    b.append(box(765, 270, 170, 184, "SD card", ["devices.jsonl  (log)", "config.txt", "whitelist.txt", "flagged.txt", "zones.txt", "touch.txt"], INFO))
    # arrows
    m = bh / 2
    b.append(arrow(220, y1 + m, 260, y1 + m))
    b.append(path_arrow(f"M220,{y2 + m} C240,{y2 + m} 240,{y1 + 80} 258,{y1 + 80}"))
    b.append(arrow(367, y1 + bh, 367, y2, None))
    b.append(arrow(220, y3 + m, 260, y3 + m))
    b.append(arrow(475, y1 + m, 520, y1 + m))
    b.append(arrow(475, y2 + m, 520, y2 + m))
    b.append(path_arrow(f"M475,{y3 + 20} C498,{y3 + 20} 498,{y2 + 95} 518,{y2 + 95}"))
    b.append(text(484, y2 + 122, "place", 11, MUTED))
    b.append(arrow(620, y2 + bh - 0, 620, y3))
    b.append(arrow(475, y3 + 75, 520, y3 + 75, None, dashed=True))
    b.append(text(478, y3 + 95, "zone", 11, MUTED))
    b.append(arrow(720, y1 + m, 765, y1 + m))
    b.append(path_arrow(f"M720,{y3 + m} C742,{y3 + m} 742,{y1 + 125} 763,{y1 + 125}"))
    b.append(path_arrow(f"M720,{y2 + 70} C742,{y2 + 70} 742,{300} 763,{300}"))
    b.append(text(727, y2 + 62, "log", 11, MUTED))
    return svg(W, H, "\n".join(b), "Architecture: WiFi, Bluetooth and GPS inputs flow through scanner, signatures, position, tracker and alerts to the screen and SD card")


# ---------------------------------------------------------------- places
def places():
    W, H = 960, 470
    b = [text(30, 42, "Places come from your movement, not from GPS jitter", 22, TEXT, 700),
         text(30, 66, "A new place starts after you move 200 m (6+ satellites, outside safe places). A device seen in 3 places raises a Following alert.", 13.5, MUTED)]
    # home safe place
    hx, hy, hr = 165, 285, 105
    b.append(f'<circle cx="{hx}" cy="{hy}" r="{hr}" fill="{OK}" fill-opacity="0.10" stroke="{OK}" stroke-width="1.5" stroke-dasharray="6 5"/>')
    b.append(text(hx, hy - hr - 12, "Home: safe place (250 m)", 13, OK, 600, "middle"))
    # indoor drift scribble
    pts = [(0, 0), (14, -9), (6, -22), (26, -30), (18, -48), (40, -44), (34, -62), (52, -58), (48, -40), (60, -30), (44, -18), (58, -6), (38, 4), (46, 20), (24, 14), (16, 30), (2, 18)]
    d = "M" + " L".join(f"{hx - 30 + x},{hy + 20 + y}" for x, y in pts)
    b.append(f'<path d="{d}" fill="none" stroke="{WARN}" stroke-width="1.4" stroke-linejoin="round" opacity="0.9"/>')
    for x, y in pts[::3]:
        b.append(f'<circle cx="{hx - 30 + x}" cy="{hy + 20 + y}" r="2.2" fill="{WARN}"/>')
    b.append(text(hx, hy + 62, "Indoor GPS drift:", 12, WARN, 600, "middle"))
    b.append(text(hx, hy + 78, "~300 m in 2 minutes", 12, MUTED, anchor="middle"))
    # neighbor router
    b.append(f'<rect x="{hx - 52}" y="{hy - 78}" width="14" height="14" rx="3" fill="{MUTED}"/>')
    b.append(text(hx - 32, hy - 66, "neighbor's router:", 11.5, MUTED))
    b.append(text(hx - 32, hy - 52, "never counts", 11.5, MUTED))
    # route
    route = [(hx + hr - 6, hy - 10), (330, 250), (470, 205), (610, 232), (750, 188), (905, 208)]
    d = f"M{route[0][0]},{route[0][1]} " + " ".join(f"L{x},{y}" for x, y in route[1:])
    b.append(f'<path d="{d}" fill="none" stroke="{MUTED}" stroke-width="2" stroke-dasharray="2 5" stroke-linecap="round"/>')
    b.append(text(905, 232, "you", 12, MUTED, anchor="end"))
    # places
    for i, (x, y) in enumerate(route[1:], 1):
        b.append(f'<circle cx="{x}" cy="{y}" r="15" fill="{PANEL}" stroke="{S1}" stroke-width="2"/>')
        b.append(text(x, y + 5, f"P{i}", 12, TEXT, 700, "middle"))
    # spacing marker between P1 and P2
    b.append(f'<line x1="330" y1="288" x2="470" y2="243" stroke="{LINE}" stroke-width="1"/>')
    b.append(text(392, 290, "≥ 200 m", 12, MUTED, anchor="middle", extra=' transform="rotate(-17 392 290)"'))
    # device A follows: seen at P1, P2, P3
    for (x, y) in route[1:4]:
        b.append(f'<circle cx="{x + 18}" cy="{y - 20}" r="6" fill="{S2}" stroke="{SURF}" stroke-width="2"/>')
    b.append(f'<rect x="560" y="96" width="330" height="62" rx="10" fill="{PANEL}" stroke="{ALERT}"/>')
    b.append(f'<circle cx="580" cy="118" r="6" fill="{S2}"/>')
    b.append(text(594, 122, "Unknown phone seen at P1, P2, P3", 13, TEXT, 600))
    b.append(text(580, 145, "3 places → FOLLOWING alert", 13, ALERT, 700))
    b.append(path_arrow("M600,158 C590,180 600,200 615,212"))
    # device B: cafe hotspot at P2 only
    b.append(f'<circle cx="452" cy="232" r="6" fill="{S3}" stroke="{SURF}" stroke-width="2"/>')
    b.append(f'<rect x="380" y="330" width="250" height="56" rx="10" fill="{PANEL}" stroke="{LINE}"/>')
    b.append(f'<circle cx="400" cy="352" r="6" fill="{S3}"/>')
    b.append(text(414, 356, "Café hotspot seen only at P2", 13, TEXT, 600))
    b.append(text(400, 376, "1 place → no alert", 12.5, OK, 600))
    b.append(path_arrow("M452,330 L452,246"))
    # legend / rule box
    b.append(f'<rect x="680" y="300" width="250" height="140" rx="10" fill="{PANEL}" stroke="{LINE}"/>')
    rules = [("A place counts only with", TEXT), ("6+ GPS satellites", MUTED), ("outside every safe place", MUTED),
             ("Safe place = GPS circle", TEXT), ("or 3 of its 8 saved WiFi", MUTED), ("access points heard", MUTED)]
    for i, (s, c) in enumerate(rules):
        b.append(text(696, 326 + i * 18 + (8 if i >= 3 else 0), s, 12.5, c, 600 if c == TEXT else 400))
    return svg(W, H, "\n".join(b), "Places diagram: indoor GPS drift stays inside the Home safe place; a phone seen at places P1 to P3 raises a following alert; a cafe hotspot seen once does not")


# ---------------------------------------------------------------- score
def score():
    W, H = 960, 450
    x0, x1 = 300, 860
    scale = (x1 - x0) / 100
    rows = [  # label, sub, places, dwell, sig
        ("Neighbor's router", "always near, 0 places", 0, 25, 0),
        ("Café hotspot", "1 place, 6 min", 17, 15, 0),
        ("Unknown phone", "3 places, 4 min", 50, 10, 0),
        ("Tile tracker", "2 places, 12 min", 33, 25, 15),
        ("AirTag away from owner", "3 places, 15 min", 50, 25, 25),
    ]
    b = [text(30, 42, "Threat score: places + time nearby + signature", 22, TEXT, 700),
         text(30, 66, "Each device scores 0-100. 40 or more shows amber (watching); the Home screen turns red at 75.", 13.5, MUTED)]
    # legend
    lx = 300
    for c, name in ((S1, "Places seen (up to 50)"), (S2, "Time near you (up to 25)"), (S3, "Signature (up to 25)")):
        b.append(f'<rect x="{lx}" y="84" width="14" height="14" rx="3" fill="{c}"/>')
        b.append(text(lx + 20, 96, name, 12.5, TEXT))
        lx += 190
    top, rh = 148, 50
    # grid + thresholds
    for v in (0, 25, 50, 75, 100):
        x = x0 + v * scale
        b.append(f'<line x1="{x}" y1="{top - 8}" x2="{x}" y2="{top + rh * len(rows)}" stroke="{LINE}" stroke-width="1"/>')
        b.append(text(x, top + rh * len(rows) + 18, str(v), 11.5, MUTED, anchor="middle"))
    for v, c, name in ((40, WARN, "40 watching"), (75, ALERT, "75 alert")):
        x = x0 + v * scale
        b.append(f'<line x1="{x}" y1="{top - 14}" x2="{x}" y2="{top + rh * len(rows)}" stroke="{c}" stroke-width="1.5" stroke-dasharray="4 4"/>')
        b.append(text(x, top - 18, name, 11.5, c, 600, "middle"))
    for i, (label, sub, p, d, s) in enumerate(rows):
        y = top + i * rh + 12
        total = p + d + s
        b.append(text(30, y + 12, label, 14, TEXT, 600))
        b.append(text(30, y + 29, sub, 12, MUTED))
        b.append(f'<clipPath id="bar{i}"><rect x="{x0}" y="{y}" width="{max(total * scale, 1)}" height="24" rx="4"/></clipPath>')
        g = [f'<g clip-path="url(#bar{i})">']
        cx = x0
        for v, c in ((p, S1), (d, S2), (s, S3)):
            if v <= 0:
                continue
            w = v * scale
            g.append(f'<rect x="{cx}" y="{y}" width="{w}" height="24" fill="{c}"/>')
            cx += w
            g.append(f'<rect x="{cx - 1}" y="{y}" width="2" height="24" fill="{SURF}"/>')  # 2px surface gap
        g.append("</g>")
        b.append("\n".join(g))
        state, sc = ("alert", ALERT) if total >= 75 else ("watching", WARN) if total >= 40 else ("clear", OK)
        bx = x0 + total * scale + 10
        b.append(f'<rect x="{bx}" y="{y + 1}" width="34" height="22" rx="5" fill="{sc}"/>')
        b.append(text(bx + 17, y + 17, str(total), 13, "#111111", 700, "middle"))
        b.append(text(bx + 42, y + 17, state, 12.5, TEXT))
    b.append(text(30, H - 20, "Places: 50 × places / alert threshold (3).  Time: 25 × minutes / tracker minutes (10).  Signature: High 25, Medium 15, Low 5.", 12, MUTED))
    return svg(W, H, "\n".join(b), "Threat score chart: five example devices with stacked places, time-near-you and signature points, from a neighbor's router at 25 to an AirTag away from its owner at 100")


# ---------------------------------------------------------------- alert flow
def alert_flow():
    W, H = 960, 440
    b = [text(30, 42, "From sighting to decision", 22, TEXT, 700),
         text(30, 66, "Checks run on every sighting; one alert shows at a time and the rest queue behind it (+N MORE).", 13.5, MUTED)]
    b.append(box(30, 100, 170, 96, "Sighting", ["WiFi beacon or", "BLE advertisement", "(ignored list skipped)"], S1))
    b.append(box(240, 100, 260, 150, "Checks", ["Flagged: MAC or name on the flag list", "   (also inside safe places)", "Following: seen in 3+ places", "Tracker: High/Medium tag near you", "   10+ min, or any tag in 2+ places"], S2))
    # alert card
    b.append(f'<rect x="540" y="100" width="170" height="150" rx="10" fill="{PANEL}" stroke="{ALERT}" stroke-width="1.5"/>')
    b.append(f'<rect x="540" y="100" width="170" height="36" rx="10" fill="{ALERT}"/><rect x="540" y="120" width="170" height="16" fill="{ALERT}"/>')
    b.append(text(625, 124, "ALERT", 15, "#111111", 800, "middle"))
    for i, s in enumerate(["full screen, wakes", "the display", "", "+N MORE if others", "are waiting"]):
        b.append(text(556, 160 + i * 17, s, 12.5, MUTED))
    b.append(arrow(200, 148, 240, 148))
    b.append(arrow(500, 175, 540, 175))
    outcomes = [("Dismiss", "alert again after 3", "more places", PANEL2, TEXT),
                ("Watch", "amber highlight; alert", "again after 5 places", WARN, "#111111"),
                ("Ignore", "added to the ignore list;", "never alerts", OK, "#111111"),
                ("Flag", "added to the flag list;", "alerts every time", ALERT, "#111111")]
    for i, (name, l1, l2, c, fg) in enumerate(outcomes):
        y = 100 + i * 74
        b.append(f'<rect x="770" y="{y}" width="160" height="66" rx="10" fill="{PANEL}" stroke="{LINE}"/>')
        b.append(f'<rect x="782" y="{y + 10}" width="64" height="22" rx="6" fill="{c}"/>')
        b.append(text(814, y + 26, name, 12.5, fg, 700, "middle"))
        b.append(text(782, y + 47, l1, 11, MUTED))
        b.append(text(782, y + 60, l2, 11, MUTED))
        b.append(path_arrow(f"M710,175 C740,175 740,{y + 30} 768,{y + 30}"))
    b.append(text(930, 420, "The alert screen offers Dismiss, Watch and Ignore; Flag is on Device detail.", 11.5, MUTED, anchor="end"))
    b.append(text(30, 290, "Inside a safe place only flag-list matches alert.", 13, OK, 600))
    b.append(text(30, 310, "A tracker's dwell time restarts after 3 minutes without a sighting.", 13, MUTED))
    return svg(W, H, "\n".join(b), "Alert flow: a sighting goes through flag, following and tracker checks to a full-screen alert, which the user answers with Dismiss, Watch, Ignore or Flag")


# ---------------------------------------------------------------- screens
DBG = "#080a0e"; DPANEL = "#1c2028"; DPANEL2 = "#343a48"; DTEXT = "#eceef2"; DMUTED = "#8c94a0"


def phone(x, y, label, inner):
    out = [f'<g transform="translate({x},{y})">',
           f'<rect x="-14" y="-14" width="268" height="348" rx="18" fill="#2a2a2a" stroke="#444"/>',
           f'<rect width="240" height="320" fill="{DBG}"/>',
           f'<clipPath id="scr{x}"><rect width="240" height="320"/></clipPath>',
           f'<g clip-path="url(#scr{x})" font-family="{FONT}">', inner, '</g>', '</g>',
           text(x + 120, y + 352, label, 13, MUTED, 600, "middle")]
    return "\n".join(out)


def status_bar(zone=None):
    s = [f'<rect width="240" height="20" fill="{DPANEL}"/>',
         text(4, 14, "GPS 7", 11, OK, 600)]
    if zone:
        s.append(text(46, 14, zone, 11, OK, 600))
    s += [text(106, 14, "Ch6", 11, DMUTED), text(148, 14, "SD", 11, OK, 600), text(236, 14, "14:32Z", 11, DTEXT, anchor="end")]
    return "\n".join(s)


def tab_bar(active):
    s = []
    for i, name in enumerate(["HOME", "DEVICES", "LISTS", "SETUP"]):
        on = i == active
        s.append(f'<rect x="{i * 60}" y="280" width="60" height="40" fill="{DPANEL2 if on else DPANEL}"/>')
        if on:
            s.append(f'<rect x="{i * 60 + 8}" y="280" width="44" height="3" fill="{INFO}"/>')
        s.append(text(i * 60 + 30, 304, name, 10, DTEXT if on else DMUTED, 600, "middle"))
    return "\n".join(s)


def badge(cx, cy, v):
    c = ALERT if v >= 75 else WARN if v >= 40 else OK
    return f'<rect x="{cx - 14}" y="{cy - 8}" width="28" height="16" rx="4" fill="{c}"/>' + text(cx, cy + 4, str(v), 10.5, "#111111", 700, "middle")


def screens():
    W, H = 960, 480
    b = [text(30, 42, "On the device (portrait, GPS antenna up)", 22, TEXT, 700),
         text(30, 66, "Illustrations of the 240 × 320 screens. Landscape is one tap away in Settings.", 13.5, MUTED)]
    # Home
    home = [status_bar(), f'<rect x="4" y="24" width="232" height="78" rx="8" fill="{WARN}"/>',
            text(120, 52, "WATCHING", 20, "#111111", 800, "middle"),
            text(120, 74, "WiFi 23   BLE 41", 12, "#111111", 600, "middle"),
            text(120, 92, "Watching 1   Top 67", 12, "#111111", 600, "middle"),
            text(6, 120, "HIGHEST SCORES", 11, DMUTED, 600)]
    cards = [("Tile tracker", "BLE -71dBm  2pl  12m", "Tile tracker", 73), ("Pixel-7a", "BLE -64dBm  3pl  4m", None, 60), ("CoffeeBar-Guest", "WiFi -80dBm  1pl  6m", None, 32)]
    for i, (n, l, sig, sc) in enumerate(cards):
        y = 128 + i * 50
        home.append(f'<rect x="4" y="{y}" width="232" height="46" rx="6" fill="{DPANEL}"/>')
        if i == 0:
            home.append(f'<rect x="4" y="{y + 6}" width="3" height="34" fill="{WARN}"/>')
        home.append(text(12, y + 17, n, 12, DTEXT, 600))
        home.append(badge(212, y + 13, sc))
        home.append(text(12, y + 31, l, 9.5, DMUTED, family=MONO))
        if sig:
            home.append(text(12, y + 42, sig, 9.5, WARN))
    home.append(tab_bar(0))
    # Devices
    dev = [status_bar()]
    for i, (n, on) in enumerate([("All", True), ("WiFi", False), ("BLE", False), ("Watch", False)]):
        dev.append(f'<rect x="{3 + i * 49}" y="24" width="46" height="22" rx="5" fill="{INFO if on else DPANEL}"/>')
        dev.append(text(26 + i * 49, 39, n, 10.5, "#111111" if on else DTEXT, 600, "middle"))
    dev.append(text(220, 39, "64", 11, DMUTED, 600, "middle"))
    rows = [(73, "B", "Tile tracker", "2p", True), (60, "B", "Pixel-7a", "3p", False), (32, "W", "CoffeeBar-Guest", "1p", False),
            (25, "W", "NETGEAR-5G", "0p", False), (18, "B", "JBL Flip 6", "1p", False), (12, "W", "xfinitywifi", "1p", False),
            (9, "B", "4e:21:9a:c0:...", "0p", False), (6, "W", "HP-Print-3B", "0p", False), (3, "B", "Galaxy Buds", "0p", False)]
    for i, (sc, t, n, p, watched) in enumerate(rows):
        y = 50 + i * 25
        bg = DPANEL if i % 2 == 0 else DBG
        dev.append(f'<rect x="0" y="{y}" width="198" height="25" fill="{bg}"/>')
        if watched:
            dev.append(f'<rect x="0" y="{y}" width="3" height="25" fill="{WARN}"/>')
        dev.append(badge(22, y + 12, sc))
        dev.append(text(44, y + 17, t, 11, INFO if t == "B" else OK, 700))
        dev.append(text(60, y + 17, n, 11, DTEXT))
        dev.append(text(194, y + 17, p, 11, DMUTED, anchor="end"))
    for i, (sym, on) in enumerate((("^", False), ("v", True))):
        dev.append(f'<rect x="202" y="{52 + i * 115}" width="36" height="111" rx="5" fill="{DPANEL2 if on else DPANEL}"/>')
        dev.append(text(220, 112 + i * 115, sym, 16, DTEXT if on else DMUTED, 700, "middle"))
    dev.append(tab_bar(1))
    # Alert
    al = [f'<rect width="240" height="46" fill="{ALERT}"/>', text(10, 30, "TRACKER NEARBY", 17, "#111111", 800),
          text(10, 76, "Find My tag", 18, DTEXT, 700), badge(212, 70, 92),
          text(10, 98, "BLE  5c:1a:77:e0:3b:9d", 11, DMUTED, family=MONO),
          text(10, 122, "Find My tag (away from owner),", 12, DTEXT), text(10, 140, "near you 14 min", 12, DTEXT),
          text(10, 164, "+1 more alert waiting", 12, ALERT, 600),
          text(10, 188, "Dismiss: alert again after more", 9.5, DMUTED), text(10, 200, "places. Watch: keep it highlighted.", 9.5, DMUTED),
          text(10, 212, "Ignore: never alert.", 9.5, DMUTED)]
    for i, (n, c, fg) in enumerate((("Dismiss", DPANEL2, DTEXT), ("Watch", WARN, "#111111"), ("Ignore", OK, "#111111"))):
        al.append(f'<rect x="{i * 80 + 2}" y="266" width="76" height="52" rx="5" fill="{c}"/>')
        al.append(text(i * 80 + 40, 297, n, 13, fg, 700, "middle"))
    b.append(phone(60, 96, "Home: status and the 3 highest scores", "\n".join(home)))
    b.append(phone(360, 96, "Devices: sorted by score, filter chips", "\n".join(dev)))
    b.append(phone(660, 96, "Alert: one decision, three buttons", "\n".join(al)))
    return svg(W, H, "\n".join(b), "Illustrations of three device screens in portrait: Home with a Watching status tile and top devices, the Devices list sorted by score, and a Tracker Nearby alert")


# ---------------------------------------------------------------- XIAO wiring
NET_COLOR = {"3V3": S2, "GND": MUTED, "SDA": S3, "SCL": S3}


def net(x, y, name, anchor="start"):
    """Net label pill; labels with the same name are connected"""
    w = 78
    x0 = x if anchor == "start" else x - w
    c = NET_COLOR.get(name, S1)
    return (f'<rect x="{x0}" y="{y - 10}" width="{w}" height="20" rx="10" fill="{PANEL2}" stroke="{c}" stroke-width="1.4"/>'
            + text(x0 + w / 2, y + 4.5, name, 11.5, TEXT, 600, "middle", MONO))


def part(x, y, w, title, lines, pins, side, accent):
    """A component box with pins on one side ("right" or "left"), each to a net label"""
    h = 44 + len(lines) * 16 + len(pins) * 26 + 6
    b = [f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="{PANEL}" stroke="{LINE}"/>',
         f'<rect x="{x}" y="{y + 12}" width="4" height="{h - 24}" rx="2" fill="{accent}"/>',
         text(x + 16, y + 26, title, 14.5, TEXT, 600)]
    for i, l in enumerate(lines):
        b.append(text(x + 16, y + 46 + i * 16, l, 12, MUTED))
    py = y + 44 + len(lines) * 16 + 14
    for pin, n in pins:
        if side == "right":
            b.append(text(x + w - 10, py + 4, pin, 12, TEXT, 400, "end", MONO))
            if n:
                b.append(f'<line x1="{x + w}" y1="{py}" x2="{x + w + 16}" y2="{py}" stroke="{MUTED}" stroke-width="1.6"/>')
                b.append(net(x + w + 18, py, n))
        else:
            b.append(text(x + 10, py + 4, pin, 12, TEXT, 400, "start", MONO))
            if n:
                b.append(f'<line x1="{x - 16}" y1="{py}" x2="{x}" y2="{py}" stroke="{MUTED}" stroke-width="1.6"/>')
                b.append(net(x - 18, py, n, "end"))
        py += 26
    return "\n".join(b), h


def xiao_wiring():
    W, H = 1110, 640
    b = [text(30, 42, "Pocket build: XIAO ESP32-S3 wiring", 22, TEXT, 700),
         text(30, 66, "Pins with the same label are connected. Everything runs on 3V3; the XIAO is powered over USB-C.", 13.5, MUTED)]
    # The XIAO, USB-C at the top; pins as on the board (left D0-D6, right 5V, GND, 3V3, D10-D7)
    bx, by, bw, bh = 490, 110, 180, 400
    b.append(f'<rect x="{bx + 62}" y="{by - 14}" width="56" height="22" rx="6" fill="{PANEL2}" stroke="{LINE}"/>')
    b.append(text(bx + 90, by + 1, "USB-C", 10.5, MUTED, 600, "middle"))
    b.append(f'<rect x="{bx}" y="{by}" width="{bw}" height="{bh}" rx="12" fill="{PANEL}" stroke="{S1}" stroke-width="1.6"/>')
    b.append(text(bx + bw / 2, by + 34, "Seeed XIAO", 15, TEXT, 700, "middle"))
    b.append(text(bx + bw / 2, by + 52, "ESP32-S3", 15, TEXT, 700, "middle"))
    b.append(text(bx + bw / 2, by + bh - 18, "BOOT button: same as D2", 10.5, MUTED, 400, "middle"))
    left = [("D0", "GPIO1", None), ("D1", "GPIO2", "BUZZER"), ("D2", "GPIO3", "BUTTON"), ("D3", "GPIO4", None),
            ("D4", "GPIO5", "SDA"), ("D5", "GPIO6", "SCL"), ("D6", "GPIO43", "GPS_RX")]
    right = [("5V", "", None), ("GND", "", "GND"), ("3V3", "", "3V3"), ("D10", "GPIO9", None),
             ("D9", "GPIO8", None), ("D8", "GPIO7", None), ("D7", "GPIO44", "GPS_TX")]
    for i, (pin, gpio, n) in enumerate(left):
        y = by + 92 + i * 44
        b.append(text(bx + 12, y + 4, pin, 13, TEXT if n else MUTED, 600, "start", MONO))
        if gpio:
            b.append(text(bx + 46, y + 4, gpio, 10.5, MUTED, 400, "start", MONO))
        if n:
            b.append(f'<line x1="{bx - 20}" y1="{y}" x2="{bx}" y2="{y}" stroke="{MUTED}" stroke-width="1.6"/>')
            b.append(net(bx - 22, y, n, "end"))
    for i, (pin, gpio, n) in enumerate(right):
        y = by + 92 + i * 44
        b.append(text(bx + bw - 12, y + 4, pin, 13, TEXT if n else MUTED, 600, "end", MONO))
        if gpio:
            b.append(text(bx + bw - 48, y + 4, gpio, 10.5, MUTED, 400, "end", MONO))
        if n:
            b.append(f'<line x1="{bx + bw}" y1="{y}" x2="{bx + bw + 20}" y2="{y}" stroke="{MUTED}" stroke-width="1.6"/>')
            b.append(net(bx + bw + 22, y, n))
    # Left column: buzzer, button, display
    x0, w0 = 30, 210
    s_, h = part(x0, 100, w0, "Piezo buzzer", ["Passive, driven straight", "from the pin (no transistor)"],
                 [("+", "BUZZER"), ("-", "GND")], "right", S2)
    b.append(s_)
    s_, h2 = part(x0, 100 + h + 20, w0, "Push button", ["To GND; the internal", "pull-up is used (no resistor)"],
                  [("1", "BUTTON"), ("2", "GND")], "right", S2)
    b.append(s_)
    s_, _ = part(x0, 100 + h + h2 + 40, w0, "OLED 128x64", ["SH1106 driver, I2C 0x3C"],
                 [("GND", "GND"), ("VCC", "3V3"), ("SCL", "SCL"), ("SDA", "SDA")], "right", S3)
    b.append(s_)
    # Right column: GPS and power
    x1, w1 = 870, 210
    s_, h = part(x1, 100, w1, "GPS: GT-U7", ["u-blox compatible, 9600 baud", "VCC 3.3-5 V; antenna on IPEX"],
                 [("VCC", "3V3"), ("GND", "GND"), ("TXD", "GPS_TX"), ("RXD", "GPS_RX"), ("PPS", None)], "left", S1)
    b.append(s_)
    py = 100 + h + 20
    b.append(f'<rect x="{x1}" y="{py}" width="{w1}" height="118" rx="10" fill="{PANEL}" stroke="{LINE}"/>')
    b.append(f'<rect x="{x1}" y="{py + 12}" width="4" height="94" rx="2" fill="{OK}"/>')
    b.append(text(x1 + 16, py + 26, "Power", 14.5, TEXT, 600))
    for i, l in enumerate(["USB-C power bank into the", "XIAO. No battery inside; the", "XIAO's BAT pads would take", "a LiPo with its own charger."]):
        b.append(text(x1 + 16, py + 46 + i * 16, l, 12, MUTED))
    b.append(text(30, H - 20, "GPS TXD goes to the XIAO's receive pin (D7) and GPS RXD to its transmit pin (D6). "
                  "D6 is optional: the firmware only listens to the GPS.", 12.5, MUTED))
    return svg(W, H, "\n".join(b), "Wiring of the XIAO ESP32-S3 build: piezo buzzer on D1, push button on D2 to ground, "
               "SH1106 OLED on I2C D4 SDA and D5 SCL, GT-U7 GPS TXD to D7 and RXD to D6, all powered from 3V3, "
               "and the board powered by a USB-C power bank")


for name, fn in (("architecture", architecture), ("xiao-wiring", xiao_wiring), ("places", places), ("score", score), ("alert-flow", alert_flow), ("screens", screens)):
    with open(os.path.join(OUT, name + ".svg"), "w") as f:
        f.write(fn())
    print("wrote", name)

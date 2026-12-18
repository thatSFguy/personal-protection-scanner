#!/usr/bin/env python3
"""Write a made-up devices.jsonl and zones.txt for trying the log viewer.

    python3 docs/sample/make_sample.py docs/sample

Nothing here is a real recording: the route, devices and names are invented, placed
around Golden Gate Park in San Francisco. The format matches src/storage.cpp.
"""
import json
import math
import os
import random
import sys

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
random.seed(7)

HOME = (37.76940, -122.48620)
CAFE = (37.77310, -122.47210)
STORE = (37.76520, -122.45600)
PARK = (37.77080, -122.49580)


def offset(p, north_m, east_m):
    return (p[0] + north_m / 111320.0,
            p[1] + east_m / (111320.0 * math.cos(math.radians(p[0]))))


def dist(a, b):
    dy = (a[0] - b[0]) * 111320.0
    dx = (a[1] - b[1]) * 111320.0 * math.cos(math.radians(a[0]))
    return math.hypot(dx, dy)


def mac(prefix=None, random_ble=False):
    b = [random.randint(0, 255) for _ in range(6)]
    if random_ble:
        b[0] |= 0xC0  # random static address
    if prefix:
        b[:3] = [int(x, 16) for x in prefix.split(":")]
    return ":".join(f"{x:02x}" for x in b)


# Devices: fixed ones have a position and range; "with" ones move with you
devices = []


def fixed(at, n, kind, names, rng=60, sig=""):
    for i in range(n):
        p = offset(at, random.uniform(-90, 90), random.uniform(-90, 90))
        devices.append(dict(mac=mac(), name=names[i % len(names)] if names else "", type=kind,
                            pos=p, range=rng, sig=sig, ch=random.choice([1, 6, 11]) if kind == "wifi" else 0))


fixed(HOME, 14, "wifi", ["NETGEAR42", "Linksys-2G", "xfinitywifi", "TheSmiths", "DIRECT-roku", "Pixel_Hotspot", "ATT8kq2", ""])
fixed(CAFE, 9, "wifi", ["CafeGuest", "CafeStaff", "Square-POS", "xfinitywifi", ""])
fixed(STORE, 8, "wifi", ["StoreWiFi", "Store-IoT", "HP-Print-3F", ""])
fixed(PARK, 3, "wifi", ["ParkWiFi", ""])
fixed(CAFE, 1, "ble", [""], rng=40, sig="tile")          # a Tile left at the cafe
devices[-1]["svc"] = 0xFEED
fixed(HOME, 3, "ble", ["", "Galaxy Buds", ""], rng=40)
# A camera with a vendor prefix that is in flagged.txt by default
devices.append(dict(mac=mac("c0:56:e3"), name="HIK-CAM-0291", type="wifi", pos=offset(STORE, 30, -40), range=70, sig="", ch=6))
# Your own watch (a Garmin, by its Bluetooth company ID): with you everywhere, the kind of thing to Ignore
devices.append(dict(mac=mac(random_ble=True), name="", type="ble", pos=None, range=0, sig="", ch=0, own=True, co=0x0087))
# An AirTag-style tracker that follows you from home to the cafe and store
tracker = dict(mac=mac(random_ble=True), name="", type="ble", pos=None, range=0, sig="findmy", ch=0, follow=True, co=0x004C)
devices.append(tracker)

# Surveillance equipment along the road from the cafe to the store. These use their own random
# generator so adding them didn't change the rest of the sample.
extra = random.Random(11)
def extra_mac(prefix=None, random_ble=False):
    b = [extra.randint(0, 255) for _ in range(6)]
    if random_ble:
        b[0] |= 0xC0
    if prefix:
        b[:3] = [int(x, 16) for x in prefix.split(":")]
    return ":".join(f"{x:02x}" for x in b)
POLE = offset((CAFE[0] + (STORE[0] - CAFE[0]) * 0.55, CAFE[1] + (STORE[1] - CAFE[1]) * 0.55), 25, 0)
# A Flock camera: WiFi probe requests from Flock Safety's MAC prefix, no network name
devices.append(dict(mac=extra_mac("b4:1e:52").upper(), name="", type="wifi", pos=POLE, range=110, sig="flock", ch=6, rng=extra))
# Its battery pack, over Bluetooth
devices.append(dict(mac=extra_mac(random_ble=True), name="Penguin-4417203958", type="ble", pos=POLE, range=70, sig="penguin", ch=0, rng=extra))
# A Raven gunshot detector near the store
devices.append(dict(mac=extra_mac(random_ble=True), name="", type="ble", pos=offset(STORE, -40, 50), range=100, sig="raven", ch=0, svc=0x3100, rng=extra))


def route(points, step=30):
    out = []
    for a, b in zip(points, points[1:]):
        n = max(1, int(dist(a, b) / step))
        for i in range(n):
            t = i / n
            out.append((a[0] + (b[0] - a[0]) * t + random.gauss(0, 0.00003),
                        a[1] + (b[1] - a[1]) * t + random.gauss(0, 0.00003)))
    out.append(points[-1])
    return out


lines = []
# Two outings, two power-ups (ts restarts at 0 each time)
sessions = [
    (1797325200, [HOME, CAFE, STORE, HOME], True),    # 2026-12-15 09:00 UTC: tracker along
    (1797411600, [HOME, PARK, HOME], False),          # 2026-12-16 09:00 UTC: no tracker
]
for start, stops, with_tracker in sessions:
    path = route(stops)
    ts = 25
    last_cell = {}
    for i, p in enumerate(path):
        ts += random.randint(18, 30)
        if any(dist(p, s) < 60 for s in stops):
            ts += random.randint(30, 90)  # linger at each stop
        cell = f"{int((p[0] + 90) * 3000):x}{int((p[1] + 180) * 3000):x}"[:12]  # stand-in cell id
        for d in devices:
            if d.get("own"):
                seen = True
            elif d.get("follow"):
                seen = with_tracker and 0.15 < i / len(path) < 0.92
            else:
                seen = dist(p, d["pos"]) < d["range"] and d.get("rng", random).random() < 0.8
            if not seen or last_cell.get(d["mac"]) == cell:
                continue
            last_cell[d["mac"]] = cell
            r = d.get("rng", random)
            rssi = -45 - r.randint(0, 40) if d["pos"] is None else int(-40 - dist(p, d["pos"]) * 0.6 - r.randint(0, 8))
            rec = {
                "mac": d["mac"], "name": d["name"], "rssi": rssi, "type": d["type"],
                "channel": d["ch"], "lat": round(p[0], 6), "lon": round(p[1], 6),
                "cell": cell, "sig": d["sig"], "ts": ts, "utc": start + ts}
            if "co" in d: rec["co"] = d["co"]
            if "svc" in d: rec["svc"] = d["svc"]
            lines.append(json.dumps(rec, separators=(",", ":")))

with open(os.path.join(OUT, "devices.jsonl"), "w") as f:
    f.write("\n".join(lines) + "\n")
with open(os.path.join(OUT, "zones.txt"), "w") as f:
    f.write(f"Home,{HOME[0]:.6f},{HOME[1]:.6f},150,\n")
with open(os.path.join(OUT, "flagged.txt"), "w") as f:
    f.write("# Hikvision\nc0:56:e3\n")
print(len(lines), "sightings")

# Personal Protection Scanner

A counter-surveillance device on the ESP32 Cheap Yellow Display (CYD, ESP32-2432S028R). It passively scans WiFi and BLE, tags each sighting with a GPS location cell, and alerts when a device keeps showing up in different places as you move (possible following), or when a device matches a flagged MAC or name prefix.

A revamp is in progress; see "Revamp plan" below.

## Hardware

- **Board**: ESP32-2432S028R (2.8" ILI9341, 240x320, resistive XPT2046 touch), the single-USB micro-B variant
- **GPS**: UART2 at 9600 baud, ESP32 RX = GPIO22, ESP32 TX = GPIO27
- **SD card**: onboard slot, VSPI, CS = GPIO5

### Pin map (as used by the code)
- TFT (HSPI): MOSI 13, MISO 12, SCLK 14, CS 15, DC 2, RST -1, backlight 21
- Touch (software SPI): CS 33, MOSI 32, MISO 39, CLK 25
- GPS: RX 22, TX 27
- SD: CS 5

## Build

- Host tests (no board needed): `g++ -std=c++17 -I src test/host/test_signatures.cpp src/signatures.cpp -o /tmp/t && /tmp/t`

- PlatformIO env `esp32-2432s028r` (board `esp32dev`, Arduino framework)
- Libraries: NimBLE-Arduino, TinyGPSPlus, SD, SixCell v1.0.0 (S2 cell IDs), and TFT_eSPI vendored in `lib/TFT_eSPI`
- **The active display config is `lib/TFT_eSPI/User_Setup.h`** (the Marauder CYD setup with SOFTSPI touch and the HSPI port).
- Touch calibration is hard-coded in `src/ui.cpp` (`touchCal`, one row per rotation; rotation 0 is the measured v0.5 portrait calibration, the others are derived from it). Every tap is printed to serial as `Touch x,y`

## SD card files

- `/devices.jsonl`: one JSON object per line, written when a device enters a new cell:
  `{"mac":"AA:BB:CC:DD:EE:FF","name":"MyPhone","rssi":-45,"type":"ble","channel":0,"lat":37.774900,"lon":-122.419400,"cell":"G18...","sig":"findmy","ts":1234}`
  `ts` is seconds since boot, not wall-clock time. `cell` is SixCell text (Crockford base32), empty without a GPS fix. `sig` is the built-in signature key (`findmy`, `tile`, `samsung`) or empty. Logs written by v0.5 have `grid` (GARSplus) instead.
- `/config.txt`: `cellLevel` (S2 level 10-24, default 18 = about 35 m; a v0.5 `gridSize` in meters is converted), following threshold (places), max devices, channel hop ms, BLE scan interval s, `dwellAlertMin` (minutes a tracker must stay near you before it alerts, default 10)
- `/whitelist.txt`: MACs ignored by alerts
- `/flagged.txt`: MACs and name prefixes that alert at once (a default list is created on first boot)

## How it works today

- WiFi: promiscuous mode, management frames only, hopping channels 1-13
- BLE: NimBLE active scan every few seconds
- Each device counts the places it was seen in: a cell counts as a new place only if it is not the same as, or next to, a place already counted (SixCell 3x3 neighbors), so jitter across a cell edge never counts. When the count reaches `followGrids`, a following alert fires. Places end up at least 2 cells apart (about 60 m at level 18).
- Dwell: how long a device has been near you without a gap of more than 3 minutes (works without GPS)
- Built-in BLE signatures (`src/signatures.cpp`, from public Bluetooth SIG numbers): Find My away from owner (High), Tile (Medium), Samsung Find `FD5A` (Low; phones send it too)
- Threat score 0-100: places (up to 50) + dwell (up to 25) + signature (High 25, Medium 15, Low 5); 40 or more = "watching"
- Alerts, one at a time: Flagged (flag list match), Following (places >= threshold), Tracker (High/Medium tracker near you for `dwellAlertMin`, or any tracker in 2+ places)
- Limitation: Find My and most phones rotate their BLE MAC (about every 15 minutes or less), so each rotation looks like a new device and its places and dwell start over
- Screens: Scan, Whitelist, Flag, Config, plus a full-screen alert with Monitor and Dismiss buttons
- Code layout (`src/`):
  - `main.cpp`: setup and loop only
  - `config`: settings and `/config.txt`
  - `storage`: SD card and the `/devices.jsonl` log
  - `lists`: whitelist and flag list
  - `position`: GPS and the current SixCell cell
  - `scanner`: WiFi sniffer, channel hopping and BLE scans
  - `tracker`: device table, place counting, dwell time and the threat score
  - `signatures`: built-in BLE signatures (pure C++, host-tested)
  - `alerts`: alert checks and actions
  - `ui`: screen manager, status bar, tab bar, touch, backlight; `ui_core` shared drawing and layout; `ui_home`, `ui_devices` (list + detail), `ui_alert`, `ui_lists`, `ui_settings`

## Revamp plan

0. Git baseline, docs cleanup, module split (done)
1. Workflow (done): see `docs/ui-workflow.md`
2. Replace GARSplus with SixCell; signatures, dwell time and threat score (done). Possible later: more signatures (camera OUIs are in the user flag list for now)
3. New UI (done, needs hands-on testing): portrait by default (GPS antenna up), landscape selectable; TFT_eSPI with an 8-bit strip sprite (no LVGL; flash is tight). Design in `docs/ui-workflow.md`. Buzzer/LED alerts are an optional setting, off by default, added later
4. Hardening: fixed-size device table, SD log rotation and batched writes, battery reading, optional buzzer

## References

- ESP32 Marauder CYD port (working CYD + GPS reference): https://github.com/Fr4nkFletcher/ESP32-Marauder-Cheap-Yellow-Display
- Chasing Your Tail NG: https://github.com/ArgeliusLabs/Chasing-Your-Tail-NG
- Pigtail (CYT on ESP32): https://github.com/benbaker76/Pigtail
- SquachWatch-CYD: https://github.com/skizzophrenic/SquachWatch-CYD
- SignalSweep-Standalone: https://github.com/pbarsamian/SignalSweep-Standalone
- flock-you (also in the project root as a zip). It has no license, so don't copy its code or data
- SixCell: https://github.com/thatSFguy/SixCell

## License

For educational and personal security use. Follow local laws on radio monitoring.

# Personal Protection Scanner

A counter-surveillance device on the ESP32 Cheap Yellow Display (CYD, ESP32-2432S028R). It passively scans WiFi and BLE, tags each sighting with a GPS location cell, and alerts when a device keeps showing up in different places as you move (possible following), or when a device matches a flagged MAC or name prefix.

A revamp is in progress; see "Revamp plan" below.

## Hardware

- **Board**: 2.8" ESP32-32E CYD with USB-C (silkscreen "2.8\" LCD Display ESP32-32E 240x320 Resistance Touch"; ILI9341, XPT2046 touch, RGB LED, SPEAKER amp, BAT connector). Not the micro-USB ESP32-2432S028R, though the display/touch/SD pins match. Photos: `docs/images/hardware/` (regenerate with `annotate.py`)
- **GPS**: UART2 at 9600 baud. GPS TX -> ESP32 IO22, soldered at the RGB LED pad (wired that way for ESP32 Marauder first; that LED channel flickers with GPS data); GPS RX <- ESP32 IO27 on the SPI header CS pin (optional: the firmware never sends to the GPS)
- **Buzzer**: SPEAKER connector, FM8002E amp, input IO26 (ledc channel 2), amp enable IO4 active LOW (build flags SPEAKER_PIN / SPEAKER_EN_PIN / SPEAKER_EN_ON; use SPEAKER_EN_PIN=-1 on the micro-USB 2432S028R, where IO4 is the red LED). `src/buzzer.cpp`, Settings > Buzzer Off/Low/High, default Off
- **Backlight**: GPIO21 PWM on ledc channel 0, attached after `tft.init()` (init calls pinMode on TFT_BL and would detach it)
- **Free for a motor**: IO27 for a vibration motor via a transistor if the GPS RX wire is removed. IO35 header (3.3V, IO35, unlabeled, GND) is input-only, so it suits a fresh-build GPS (`GPS_RX_PIN=35`, `GPS_TX_PIN=-1` build flags); IO23/19/18 on the SPI header are shared with the SD card; the UART header 5V is only live with USB connected
- **SD card**: onboard slot, VSPI, CS = GPIO5

### Pin map (as used by the code)
- TFT (HSPI): MOSI 13, MISO 12, SCLK 14, CS 15, DC 2, RST -1, backlight 21
- Touch (software SPI): CS 33, MOSI 32, MISO 39, CLK 25
- GPS: RX 22, TX 27
- SD: CS 5

## Build

- Host tests (no board needed): `g++ -std=c++17 -I src test/host/test_signatures.cpp src/signatures.cpp -o /tmp/t && /tmp/t`

- PlatformIO env `esp32-2432s028r` (board `esp32dev`, Arduino framework); default_envs
- PlatformIO env `xiao-esp32s3`: XIAO ESP32-S3 + SH1106 OLED (I2C GPIO5/6), GPS RX GPIO44/TX GPIO43, buzzer GPIO2, BOOT button UI plus the user's external button on GPIO3 (UI_BUTTON2). `-D STORAGE_FLASH` (LittleFS on partitions_xiao.csv, ~4.8 MB, stops logging when <128 KB free), `-D BOARD_NAME="XIAO"`. Its UI is src/oled/ui_oled.cpp; the CYD UI (src/ui*.cpp) is excluded by build_src_filter. Core modules only use ui.h and `files()` from storage.h, never TFT or SD directly.
- Libraries: NimBLE-Arduino, TinyGPSPlus, SD, SixCell v1.0.0 (S2 cell IDs), and TFT_eSPI vendored in `lib/TFT_eSPI`
- **The active display config is `lib/TFT_eSPI/User_Setup.h`** (the Marauder CYD setup with SOFTSPI touch and the HSPI port).
- Touch calibration: Settings > Touch > Calibrate runs TFT_eSPI calibrateTouch for the current orientation and saves it to `/touch.txt` (`rotation,p0,p1,p2,p3,flags`). An orientation without a saved calibration calibrates automatically when chosen or at boot (portrait falls back to the measured v0.5 values in `src/ui.cpp`). Every tap is printed to serial as `Touch x,y raw rx,ry rot r`

## SD card files

- `/devices.jsonl`: one JSON object per line, written when a device enters a new cell:
  `{"mac":"AA:BB:CC:DD:EE:FF","name":"MyPhone","rssi":-45,"type":"ble","channel":0,"lat":37.774900,"lon":-122.419400,"cell":"G18...","sig":"findmy","ts":1234}`
  `ts` is seconds since boot, not wall-clock time. `cell` is SixCell text (Crockford base32), empty without a GPS fix. `sig` is the built-in signature key (`findmy`, `tile`, `samsung`) or empty. Logs written by v0.5 have `grid` (GARSplus) instead.
- `/config.txt`: `cellLevel` (S2 level 10-24, default 18 = about 35 m; a v0.5 `gridSize` in meters is converted), following threshold (places), max devices, channel hop ms, BLE scan interval s, `dwellAlertMin` (minutes a tracker must stay near you before it alerts, default 10)
- `/whitelist.txt`: MACs ignored by alerts
- `/flagged.txt`: MACs and name prefixes that alert at once (a default list is created on first boot)
- `/zones.txt`: safe places, one per line: `name,lat,lon,radiusM,bssid;bssid;...` (lat,lon 0,0 = saved without GPS, WiFi only)

## How it works today

- WiFi: promiscuous mode, management frames only, hopping channels 1-13
- BLE: NimBLE active scan every few seconds
- Places come from your own movement: a new place starts when you are `placeSpacingM` (default 200 m) from the last one, with a good fix (6+ satellites) and outside safe places. Each device counts the distinct places it was seen in; at `followGrids` a following alert fires. (Indoor GPS was seen drifting ~300 m in 2 minutes with 5 satellites and HDOP 1.6, which is why places are not cell changes.)
- Safe places (`src/zones.cpp`, Lists > Places): a GPS circle and/or a WiFi fingerprint (8 strongest fixed access points when saved; randomized MACs skipped). You are "in" one inside the circle or when enough of its APs were heard in the last 2 minutes (3 of 8, 2 of 4, 1 of 1). Inside, no places count and only flag-list alerts fire.
- SixCell cells are used for the log and the status bar.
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
  - `buzzer`: non-blocking alert tones on IO26 (SPEAKER amp)
  - Following rule (from the 2026-12-16 gym drive log: 258 false alerts with places alone): places are geographic (anchors reused within placeSpacingM, 128 kept), plus bounding-box spread >= followSpreadM (1500) and knownMin >= dwellAlertMin. The score's places part scales by spread. No places in the first 30 s after boot
  - BLE log lines carry `co` (company ID from manufacturer data) and `svc` (first 16-bit service UUID); the viewer names makers from `docs/vendors.js` (generated by `docs/tools/make_vendors.py` and committed; refresh it before releases; IEEE oui.csv must be downloaded in a browser, its server blocks scripts)
  - Viewer layout: full-window app (top bar, summary strip, table left, map + detail right); stacks below 980 px
  - Serial commands (storage.cpp): `ls`, `cat <path>`, `clearlog`, `version`, and `put <path> <size>` (whitelist/flagged/zones only: READY, raw bytes, OK/FAIL; written to .new then renamed, lists reloaded). The whitelist is stored and compared lower case (WiFi MACs arrive upper case, BLE lower); the viewer's "Copy from scanner (USB)" uses them via Web Serial. `/health.txt` logs boot reason and heap every 5 min (an unexplained restart at 89 min uptime was seen on that drive)
  - `docs/index.html`: self-contained log viewer (no external scripts; CSP allows only OpenStreetMap tiles, opt-in "Street map"). Reads devices.jsonl + zones/whitelist/flagged; mirrors the firmware score. Device names/SSIDs are attacker-controlled: render with textContent only. Sample: `docs/sample` (made-up, `make_sample.py`), open `?sample` over http
  - `ui`: screen manager, status bar, tab bar, touch, backlight; `ui_core` shared drawing and layout; `ui_home`, `ui_devices` (list + detail), `ui_alert`, `ui_lists`, `ui_settings`

## Surveillance detection
- Signatures in src/signatures.cpp have `surveillance` (fixed equipment) or `tracker` set. Surveillance: AlertKind::Surveillance once per MAC per power-up (in safe places too, setting `surveillanceAlerts`), no score points, never Following/Flagged. Keys: flock, penguin, flockble, raven; the viewer's SIGS in docs/index.html must match.
- WiFi probe requests are kept only when the source MAC prefix passes `surveillanceOui()` (Flock B4:1E:52, IEEE). Don't widen this to all probe requests: phones would flood the table.
- Sources: IEEE registry, GainSec (Raven UUIDs), DeFlock community. Do NOT copy tables or datasets from flock-you, its forks, the user's flock-scanner repo or deflock datasets: no license (or GPL). Write signatures from facts and cite them in the README.
- Host test: `g++ -std=c++17 -I src test/host/test_signatures.cpp src/signatures.cpp -o /tmp/t && /tmp/t`

## Revamp plan

0. Git baseline, docs cleanup, module split (done)
1. Workflow (done): see `docs/ui-workflow.md`
2. Replace GARSplus with SixCell; signatures, dwell time and threat score (done). Possible later: more signatures (camera OUIs are in the user flag list for now)
3. New UI (done, needs hands-on testing): portrait by default (GPS antenna up), landscape selectable; TFT_eSPI with an 8-bit strip sprite (no LVGL; flash is tight). Design in `docs/ui-workflow.md`. Buzzer alerts done (Settings > Buzzer, off by default); RGB LED alerts dropped on this board (its IO22 channel carries GPS data)
4. Hardening: fixed-size device table, SD log rotation and batched writes, battery reading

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

## Desktop app (app/)
- Tauri 2, no Node: `cargo tauri dev|build` from app/. The UI is docs/index.html; `window.__TAURI__` switches on app mode (`body.app`, `.appOnly` elements). Keep the page working in a plain browser too.
- Rust modules: serial.rs (ls/cat/clearlog/version/put), db.rs (SQLite record: sightings deduped by SHA-256 of the line, device_meta tags/notes, lists), flash.rs (espflash; merged image at 0x0 or app image at 0x10000), tiles.rs (tiles:// protocol, OSM cache 30 days, offline switch), watch.rs (plug-in events).
- Bundled firmware: `python3 app/tools/bundle_firmware.py` writes app/src-tauri/firmware/protection-scanner-<cyd|xiao>-<FW_VERSION>.bin (gitignored; CI builds it). flash.rs reads the chip ID from each image header and writes the one matching the connected chip (ESP32 = CYD, ESP32-S3 = XIAO); a mismatch is refused and the board is reset back to its firmware. Test the flasher without the UI: `cargo run --example flash -- <port> <image>`.
- Tests: `cargo test` in app/src-tauri. The UI can be tested headless with a mocked `window.__TAURI__`.

## Releasing a new version
- **Remind the user first:** before bumping the version or starting a release build (an `app-v*` tag or the app workflow), ask them to download a fresh `oui.csv` from https://standards-oui.ieee.org/oui/oui.csv in a browser (the server refuses scripts; don't try to fetch it) and put it in the scratchpad or the repo folder. Then run `python3 docs/tools/make_vendors.py <path/to/oui.csv>` (it also fetches the latest Bluetooth SIG lists) and commit `docs/vendors.js` before building. Don't commit `oui.csv` itself.
- To release, push the tag (`git tag app-vX.Y.Z && git push origin app-vX.Y.Z`): CI builds all three systems into a draft; add notes, attach the firmware .bin from the run's artifact, then publish. If a draft came from "Run workflow" instead, publishing it creates the tag, which starts a second, duplicate build: cancel that run.
- Bump the version in app/src-tauri/tauri.conf.json and Cargo.toml first; release names come from it.

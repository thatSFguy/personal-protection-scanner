# Personal Protection Scanner

A pocket counter-surveillance scanner built on the ESP32 "Cheap Yellow Display" (CYD). It listens to WiFi and Bluetooth around you, tags each sighting with where you are, and alerts you when a device keeps turning up as you move: a phone, a hotspot or a tracking tag that seems to be following you.

![Three device screens in portrait: Home, Devices and a Tracker Nearby alert](docs/images/screens.svg)

## Foreword

In 2022, Matt Edmondson, who spent two decades in US government digital forensics and teaches open-source intelligence, presented [Chasing Your Tail With a Raspberry Pi](https://infocondb.org/con/black-hat/black-hat-usa-2022/chasing-your-tail-with-a-raspberry-pi) at Black Hat USA. The idea came from a colleague at another agency. He had to meet with a confidential informant, and he was worried less about himself than about the person he was meeting: was anyone following him there? He wanted a second set of eyes, an electronic one.

Edmondson built it. Raspberry Pi 3 computers, a WiFi card in monitor mode running [Kismet](https://www.kismetwireless.net/), a small touchscreen and a battery pack, all packed into a waterproof case about the size of a shoebox. His Python code kept track of every phone and radio Kismet heard, and if one that had been nearby in the last twenty minutes turned up again, the screen showed a warning. Devices you trust, like a colleague's phone, could go on an ignore list. A month after that first conversation, he handed it over. The project lives on as [Chasing Your Tail](https://github.com/ArgeliusLabs/Chasing-Your-Tail-NG) from Argelius Labs.

This project asks the same question, *what keeps showing up wherever I go?*, but in a different form factor. The goal was to go from a carry case to a pocket: one ESP32 board with its own screen, a GPS module and a small LiPo, for about the cost of a meal out.

That comes with trade-offs. The ESP32 is not a monitor-mode WiFi card running Kismet, so this device gives up some of the RF reach of the original: it hears WiFi access points (beacons and probe responses) but not the probe requests phones send, and it has no extra radios. In exchange it adds things a pocket device needs: Bluetooth tracker signatures (AirTag-style Find My, Tile), GPS-based places instead of a time window alone, safe places like home and work so neighbors never alert, and an alert you can act on with one tap.

## What it does

- **Watches WiFi and Bluetooth continuously.** The WiFi radio listens in promiscuous mode and hops channels 1-13; Bluetooth LE is scanned every few seconds.
- **Counts the places each device is seen in.** Places come from your own movement (a new place every 200 m by default), so a device seen at home, then at the store, then at the gym, stands out.
- **Spots surveillance equipment.** Flock Safety license-plate cameras and their battery packs, and Raven gunshot detectors, get their own alert and their own marker on the map.
- **Recognizes tracking tags.** Apple Find My devices that are away from their owner (AirTag style), Tile, and Samsung Find devices, from public Bluetooth SIG identifiers.
- **Scores every device 0-100** from places, time near you and signature, and sorts the screen by it.
- **Alerts with one decision to make:** Dismiss, Watch or Ignore, right on the full-screen alert.
- **Knows your safe places.** Home, work and so on, recognized by GPS or by the WiFi access points around them, so the neighbors' devices never alert.
- **Logs everything to the SD card** as JSON lines with GPS position and an S2 cell ID ([SixCell](https://github.com/thatSFguy/SixCell)) for mapping later.
- **Keeps a personal record on your computer** with the [desktop app](#desktop-app): every copied log in one place, the history of each device, labels and notes, maps and replay, and firmware updates over USB.

## How it works

![Architecture: WiFi, Bluetooth and GPS flow through scanner, signatures, position, tracker and alerts to the screen and SD card](docs/images/architecture.svg)

Every WiFi beacon and Bluetooth advertisement becomes a **sighting**. The tracker keeps one record per device: the places it was seen in, how long it has been near you, and whether it matches a known tracker signature. Each sighting updates the device's score and runs the alert checks.

### Places, not GPS jitter

![Places diagram: indoor GPS drift stays inside the Home safe place; a phone seen at places P1 to P3 raises a following alert; a cafe hotspot seen once does not](docs/images/places.svg)

GPS indoors is unreliable: during testing the fix wandered about 300 m in two minutes while the board sat on a desk. So a "place" is not simply a new GPS cell. A new place starts only when:

- you are at least **200 m** (adjustable) from the previous place,
- the fix has **6 or more satellites**, and
- you are **outside every safe place**, and
- the scanner has been on for 30 seconds (so a safe place known by its WiFi is recognized first).

Places are geographic: coming back within 200 m of an earlier place reuses it, so driving the same road out and back doesn't double anything.

A device raises a **Following** alert when all three hold:

- it was seen in **3 places** (adjustable),
- those places are at least **1.5 km** apart (`followSpreadM` in `config.txt`), and
- it has been near you for at least **10 minutes** (the *Tracker min* setting).

The spread and time rules come from a real test drive (home → gym 5 km away → home, with two housemates). With places alone, about 250 devices would have alerted: every router along the road was seen once going and once coming back, and cars beside you in traffic picked up three places in a minute. With all three rules, only the two Bluetooth devices that rode along the whole time remained, which is exactly what *Ignore* is for.

**Safe places** are saved from the device (Lists > Places > *Save this location*). Each one stores a GPS circle and a **WiFi fingerprint**: the 8 strongest fixed access points heard at that moment (randomized phone-hotspot addresses are skipped). You are "in" a safe place when GPS puts you inside its circle, or when enough of its access points were heard in the last 2 minutes. That works indoors, even with no GPS fix at all.

### Threat score

![Threat score chart: five example devices with stacked places, time-near-you and signature points, from a neighbor's router at 25 to an AirTag away from its owner at 100](docs/images/score.svg)

| Part | Points | How |
|---|---|---|
| Places seen | up to 50 | 50 × places ÷ the alert threshold (3), scaled down when they are less than 1.5 km apart |
| Time near you | up to 25 | 25 × minutes ÷ the tracker minutes (10); restarts after a 3-minute gap |
| Signature | up to 25 | High confidence 25, Medium 15, Low 5 (surveillance equipment adds nothing: it doesn't move) |

A score of 40 or more shows amber (watching) in the lists. The score orders the screens; the alerts come from the rules below.

### Alerts

![Alert flow: a sighting goes through flag, following and tracker checks to a full-screen alert, answered with Dismiss, Watch, Ignore or Flag](docs/images/alert-flow.svg)

| Alert | Fires when |
|---|---|
| **Flagged** | the MAC or name matches the flag list (camera vendors and names are preloaded) |
| **Following** | the device was seen in 3 or more places at least 1.5 km apart, over at least 10 minutes |
| **Tracker** | a High or Medium tracker signature stays near you for 10 minutes, or any tracker is seen in 2 or more places at least 1.5 km apart |
| **Surveillance nearby** | a Flock Safety camera or battery, or a Raven gunshot detector, is heard: once per device per power-up, in safe places too. Switch off with **Camera alerts** in Settings |

Only flag-list and surveillance alerts fire inside a safe place. One alert shows at a time; others queue behind it with a "+N more" note.

#### Built-in tracker signatures

| Signature | Match | Confidence |
|---|---|---|
| Find My tag, away from owner | Apple company ID `0x004C`, payload type `0x12` with the 25-byte key | High |
| Tile | 16-bit service UUID `0xFEED` or `0xFEEC` | Medium (Tiles advertise even with their owner) |
| Samsung Find | service data UUID `0xFD5A` | Low (Galaxy phones and watches send it too) |

#### Surveillance devices

Fixed surveillance equipment gets its own alert and its own marker on the log viewer's map. It never counts as following you: a camera you drive past every day is not a stalker, just a camera.

| Signature | Match | Confidence |
|---|---|---|
| Flock Safety camera | MAC prefix `B4:1E:52` (registered to Flock Safety in the IEEE registry), over WiFi or Bluetooth; or a WiFi network named `Flock-` plus a hex ID (the camera's service hotspot) | High |
| Flock battery pack | Bluetooth name `Penguin-` plus a 10-digit serial, or `FS Ext Battery` | Medium |
| Possible Flock device | Bluetooth company ID `0x09C8` (XUNTONG, a module maker), or a name that is just a 10-digit serial | Low |
| Raven gunshot detector (SoundThinking/ShotSpotter) | two or more of the 16-bit services `0x3100`, `0x3200`, `0x3300`, `0x3400`, `0x3500` | High |

To catch the cameras, the scanner also reads WiFi **probe requests**, but only from surveillance vendors' MAC prefixes. Flock cameras send them on every channel while looking for their uplink. Probe requests from everything else, mostly phones, are still ignored.

Where these come from:
- the Flock MAC prefix is from the IEEE registry;
- the Raven services are from [Jon "GainSec" Gaines'](https://github.com/GainSec) research on Flock and Raven hardware;
- the battery names, company ID and wildcard probe requests are from the [DeFlock](https://deflock.me) community's field work.

These signatures were written for this project from those facts, not copied from other detectors. They are not verified against hardware here. Flock may change its firmware: some units reportedly stopped advertising over Bluetooth, and a camera using a randomized MAC address won't match the prefix. A missed camera doesn't mean there is none. Devices with a name in the flag list (for example `Raven-`) still alert as Flagged.

## Hardware

- **2.8" ESP32-32E "Cheap Yellow Display"** with USB-C: ESP32, ILI9341 240×320 screen, resistive touch, microSD slot, RGB LED, speaker amplifier, BAT connector. The classic micro-USB ESP32-2432S028R uses the same display, touch and SD pins.
- **GPS module** with a UART at 9600 baud and an external patch antenna. This build: GPS TX → **IO22**, GPS RX → **IO27** (optional; the firmware never sends to the GPS). A fresh build can use the IO35 header instead, with no soldering: see [Building one for this project](#building-one-for-this-project-which-connector-for-what).
- **LiPo battery** on the BAT connector, with an inline power switch
- **microSD card** (FAT32) for settings, lists and the log

![The stock board with its connectors called out: SPEAKER, SPI header with IO27, the IO35 header, RGB LED, UART, BAT, BOOT and the SD slot](docs/images/hardware/board-original.jpg)

### Wiring the GPS

![The modded board: GPS module, GPS TX to IO22 at the RGB LED pad, GPS RX to IO27 on the SPI header, power switch, battery, and the attachment points for a buzzer and a vibration motor](docs/images/hardware/board-modded.jpg)

The GPS TX wire is soldered to the **RGB LED pad that carries IO22**, the GPS input [ESP32 Marauder for the CYD](https://github.com/Fr4nkFletcher/ESP32-Marauder-Cheap-Yellow-Display) uses, because this board first ran Marauder; the same wiring works for both firmwares. That LED channel flickers while GPS data arrives, so it isn't available for alert colors. The GPS RX wire goes to **IO27**, the CS pin of the SPI header.

![In the case: the LiPo battery over the back of the board and the GPS patch antenna in the lid](docs/images/hardware/in-case.jpg)

### Building one for this project: which connector for what

The board above was wired for ESP32 Marauder first. If you are building one just for this scanner, this layout needs no soldering on the board and keeps the RGB LED free:

| Part | Connector | Pins | Notes |
|---|---|---|---|
| GPS module | 4-pin header next to the ESP32 | **3.3V** → GPS VCC, **IO35** ← GPS TX, **GND** → GND (the third pin is unlabeled: leave it) | IO35 is input-only, which is all the GPS needs: the firmware never sends to it. Use a GPS breakout that runs on 3.3 V. Set `GPS_RX_PIN=35` and `GPS_TX_PIN=-1` in `platformio.ini`. |
| Buzzer or small speaker | **SPEAKER** | 2-pin | Driven by the onboard amplifier (IO26, enabled by IO4). Passive buzzer or 8 Ω speaker. Turn it on in **Settings > Buzzer**. |
| Vibration motor | **SPI header, IO27 (CS)** | IO27 → transistor/MOSFET module input | A GPIO can't supply the ~80 mA a coin motor draws, so switch it with a small driver module. Power the motor from the battery (after the switch) or from 3.3V, with a shared GND. (Firmware support is planned.) |
| Battery | **BAT** | 2-pin | 1S LiPo with protection; put the power switch inline on the positive lead. |
| GPS antenna | the GPS module's u.FL | | A patch antenna that faces the sky when the device is carried upright. |

Pins to leave alone:

- **UART header (RXD, TXD, GND, 5V):** RXD/TXD are the USB serial log, and **5V is only live while USB is connected**, so nothing that must run on battery can be powered from it.
- **IO23, IO19, IO18** on the SPI header: shared with the SD card.
- **IO35** as an output: it is input-only.
- **IO0 (BOOT):** used as the screen on/off button.

Most CYD headers are small 1.25 mm JST-style sockets; check the pitch on your board before buying pigtail cables.

| Function | Pins |
|---|---|
| Display (HSPI) | MOSI 13, MISO 12, SCLK 14, CS 15, DC 2, backlight 21 |
| Touch (software SPI) | CS 33, MOSI 32, MISO 39, CLK 25 |
| GPS (UART2) | RX 22 (at the RGB LED pad), TX 27 (SPI header CS) |
| SD card (VSPI) | CS 5 |

Hold it in **portrait** with the GPS antenna at the top; landscape and both upside-down orientations are available in Settings.

### Pocket build: XIAO ESP32-S3

The same scanner also builds for a [Seeed XIAO ESP32-S3](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/) with a 0.96"/1.3" 128×64 SH1106 OLED: smaller than the CYD, with no touch screen and no SD card. Scanning, places, scoring, signatures, alerts and the log all work the same; the screen and storage differ.

![XIAO ESP32-S3 wiring: piezo buzzer on D1, button on D2 to GND, SH1106 OLED on D4 (SDA) and D5 (SCL), GT-U7 GPS TXD to D7 and RXD to D6, all on 3V3, powered by a USB-C power bank](docs/images/xiao-wiring.svg)

| Part | Notes |
|---|---|
| [Seeed XIAO ESP32-S3](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/) | 8 MB flash (the plain or Sense version) |
| 128×64 OLED, SH1106 driver, I2C | usually sold as 1.3"; a 0.96" SSD1306 needs a one-line change in `src/oled/ui_oled.cpp` |
| GPS module: GT-U7 | u-blox compatible, 3.3-5 V, 9600 baud; a NEO-6M breakout wires the same |
| Passive piezo buzzer | straight from the pin. A magnetic buzzer draws more current: drive it through a transistor |
| Momentary push button | to GND; the internal pull-up is used |
| USB-C power bank and cable | no battery inside the build |

| Part | XIAO pin |
|---|---|
| OLED SDA / SCL | D4 (GPIO5) / D5 (GPIO6) |
| GPS TX → | D7 (GPIO44) |
| GPS RX ← | D6 (GPIO43), optional |
| Buzzer (passive) | D1 (GPIO2) |
| Button (to GND) | D2 (GPIO3); the tiny BOOT button does the same |

Pins are build flags in the `xiao-esp32s3` section of `platformio.ini`. Not sure which pin your button is on? Build with `PLATFORMIO_BUILD_FLAGS="-D BUTTON_SCAN" pio run -e xiao-esp32s3 -t upload`, press it, and the serial log prints `BUTTON on GPIOn`.

- **Log in flash.** About 4.8 MB of the XIAO's 8 MB flash holds the log (LittleFS). When it is nearly full the scanner stops logging and the screen says **LOG FULL**: copy it off with the desktop app and clear it. Settings, lists and safe places live there too. The desktop app's copy, lists and firmware install work the same as on the CYD.
- **One button.** A button on D2 drives the screen (the XIAO's own BOOT button works too, but it's tiny and hard to press in a case). Press: next page (status, top devices, surveillance), or OK on an alert. Hold for 1.5 seconds: on an alert, Ignore that device; on the status page, save a safe place here; on top devices, change the buzzer (Off, Low, High); on surveillance, turn camera alerts on or off.
- **The rest from the app.** Settings without a button action, such as alert places and tracker minutes, stay at their defaults or come from `config.txt`. The buzzer starts at Low. A rising chirp at startup means the scanner is ready.

Tested on a XIAO: boot, GPS fix, WiFi and Bluetooth scanning, the log in flash, serial copy, the screen, the button and the buzzer. Not yet tried on it: a drive with alerts, and copying, sending lists and installing firmware from the desktop app.

## Build and flash

Requires [PlatformIO](https://platformio.org/).

```bash
git clone https://github.com/thatSFguy/personal-protection-scanner.git
cd personal-protection-scanner
pio run -t upload            # build and flash the CYD over USB
pio device monitor           # serial log at 115200 baud
pio run -e xiao-esp32s3 -t upload   # the XIAO ESP32-S3 build (see below)
```

Or skip PlatformIO: the [desktop app](#desktop-app) installs the right firmware for whichever board is plugged in.

TFT_eSPI is vendored in `lib/TFT_eSPI` with the CYD display settings in its `User_Setup.h`. NimBLE-Arduino, TinyGPSPlus and SixCell are fetched by PlatformIO.

The signature matcher has host tests that run without a board:

```bash
g++ -std=c++17 -I src test/host/test_signatures.cpp src/signatures.cpp -o /tmp/t && /tmp/t
```

## First run

1. **Touch calibration.** An orientation without a saved calibration asks you to tap an arrow in each corner. Redo it any time with Settings > Touch > *Calibrate*.
2. **Save your safe places.** At home: Lists > Places > *+ Save this location*. Tap the name to cycle Home / Work / School / Family / Friend / Gym / Other, and tap the size to set the radius.
3. **Ignore your own devices.** Open one from Devices and tap *Ignore*, or tap *Ignore* when it alerts.

The screen turns off after a minute without a touch (**Sleep after** in Settings) to save battery; the backlight is most of the board's power draw. Scanning continues while it is off. A tap, the **BOOT** button or a new alert turns it back on (the waking tap does nothing else), and BOOT also turns it off right away.

## Settings

| Setting | Default | Range |
|---|---|---|
| Place every m | 200 | 100-1000 |
| Alert places | 3 | 2-20 |
| Tracker min | 10 | 2-60 |
| Brightness % | 100 | 10-100 |
| Sleep after | 1 min | Never, 15 s, 30 s, 1 min, 2 min, 5 min, 10 min |
| Buzzer | Off | Off, Low, High (beeps once when changed) |
| Camera alerts | On | On, Off (Flock cameras and Raven detectors; they are logged either way) |
| BLE every s | 5 | 2-30 |
| WiFi hop ms | 500 | 100-5000 |
| Screen | Portrait | Portrait, Landscape, Portrait 180, Landscape 180 |

## Files on the SD card

| File | Contents |
|---|---|
| `devices.jsonl` | one line per sighting when a device enters a new cell: `{"mac","name","rssi","type","channel","lat","lon","cell","sig","ts","utc"}`, plus `co` (Bluetooth company ID) and `svc` (first 16-bit service UUID) for Bluetooth devices that send them |
| `config.txt` | the settings above, plus `followSpreadM` (how far apart places must be for a following alert, default 1500), `cellLevel` (S2 level for the log, default 18 ≈ 35 m) and `maxDevices` |
| `whitelist.txt` | ignored MACs |
| `flagged.txt` | MAC and name prefixes that always alert (created with camera vendor defaults) |
| `zones.txt` | safe places: `name,lat,lon,radiusM,bssid;bssid;...` |
| `touch.txt` | touch calibration per orientation |
| `health.txt` | a line at each boot with the restart reason, and every 5 minutes with uptime and free memory |

`ts` is seconds since boot (it restarts at 0 each power-up). `utc` is the GPS time as Unix seconds, or 0 before the GPS has the time (logs from before v0.6 don't have it). `cell` is a [SixCell](https://github.com/thatSFguy/SixCell) text ID, the same cell Google's S2 library gives, so logs can be mapped with any S2 tool.

## Desktop app

The scanner shows what's around you right now. The **Protection Scanner** desktop app, for Windows, macOS and Linux, keeps a **personal record**: every log you copy from the scanner goes into a database on your computer, so you can look back across weeks and months, not just one trip.

![The desktop app: device table scored like the scanner, your track on a street map, the selected device's places circled, and a banner offering to copy the log from the scanner that was just plugged in](docs/images/app/main.png)

*Screenshots use the made-up sample data from `docs/sample`.*

### What it does

**Your record**
- **Copy on plug-in.** Plug in the scanner and the app offers to copy its log over the USB cable: no SD card to pull out, no browser needed. Copying the same log again adds nothing, so you can copy whenever you like and then clear the scanner.
- **Look back at any time span.** Everything you've recorded, the last 7 or 30 days, or a single day.
- **History of each device.** Every day it was seen, when, and how strong. The table gets a **Days** column. **New to you** shows devices never seen before what you're viewing; **Regulars** shows the ones seen on 3 or more days.
- **Labels and notes.** Mark a device **Mine**, **Household** or **Neighbor** to hide it and stop scoring it, or **Suspicious** to always score it High. Add a note such as "Garmin watch" or "the blue car at the gym".

<p align="center"><img src="docs/images/app/device.png" width="560" alt="Device details: maker from the Bluetooth company ID, Find My signature, score, places, days in your record, label buttons with Suspicious selected, a note, and history per day with Show day buttons"></p>

**Maps**
- **Track**: your route, safe places, and where the selected device was heard, with its places circled.
- **Busy places**: how many different devices were heard in each spot.
- **Replay**: play a trip back at 30, 120 or 600 times real speed; devices light up as you pass them.
- **Makers**: which brands you passed, from Bluetooth company IDs and MAC prefixes.
- **Offline maps**: street tiles are cached for 30 days, and an **Offline** switch uses only saved tiles.

![Busy places: a blue grid over the route, darker for fewer devices and lighter for more, next to the Makers breakdown](docs/images/app/busy-places.png)

**Scanner management** (the **Scanner…** button)
- **Lists**: edit the ignore list, flag list and safe places, add every device you labeled with one click, and send them to the scanner. The scanner uses them immediately. The app first checks that the lists on the scanner haven't changed since it read them, so anything you tapped on the scanner is never overwritten.
- **Firmware**: shows the scanner's version and installs the firmware that comes with the app (or a `.bin` file) over USB. The app carries firmware for both the CYD and the XIAO, writes the one that fits the board plugged in, and refuses a file built for the other board. It works on a board that has never run this project, for example a fresh CYD or one that ran Marauder. The SD card, settings and lists are kept. No PlatformIO needed.

<p align="center"><img src="docs/images/app/scanner-lists.png" width="49%" alt="Scanner dialog, Lists tab: ignore list, flag list and safe places text boxes with a Send to scanner button"> <img src="docs/images/app/scanner-firmware.png" width="49%" alt="Scanner dialog, Firmware tab: firmware on the scanner v0.6-dev, Install v0.6-dev (comes with the app), Install from a file"></p>

### Install

Download the installer for your system from the [Releases](../../releases) page:

| System | File | First launch |
|---|---|---|
| Windows | `Protection.Scanner_<version>_x64-setup.exe` (or `.msi`) | SmartScreen warns about an unknown publisher: **More info**, then **Run anyway** |
| macOS | `.dmg` | right-click the app, **Open**, then **Open** again |
| Linux | `.deb` (Debian, Ubuntu), `.rpm` or `.AppImage` | `sudo apt install ./Protection.Scanner_<version>_amd64.deb` |

The installers aren't code-signed yet, which is why the warnings appear. On Linux, if the scanner's port can't be opened, add yourself to the `dialout` group (`sudo usermod -aG dialout $USER`) and log in again. On Windows, the CH340 USB driver installs by itself on most machines; if no port shows up, install it from the chip maker, WCH.

### Privacy

Everything stays on your computer, in `record.sqlite` in the app's data folder ([where that is](app/README.md#where-your-data-lives)). The app has no account, no telemetry and no cloud. The only time it goes online is to fetch street-map tiles from OpenStreetMap, and only while **Street map** is on. Back up your record by copying that one file.

### How it's built

It's a [Tauri 2](https://tauri.app) app: a small Rust backend (native serial, SQLite, the flasher, the tile cache) around the same page as the web viewer below, [`docs/index.html`](docs/index.html). That page turns on the app features when it runs inside the app, so the app and the website never drift apart. The Windows installer is about 5 MB. Building it yourself, tests and releases: [app/README.md](app/README.md).

## Viewing your logs

**Open it: https://thatsfguy.github.io/personal-protection-scanner/** ([try it with sample data](https://thatsfguy.github.io/personal-protection-scanner/?sample))

[`docs/index.html`](docs/index.html) is a log viewer that runs entirely in the browser. Two ways to get the files in:

- **Copy from scanner (USB)**: plug the scanner into the computer and click the button (Chrome or Edge). The page copies `devices.jsonl`, `zones.txt`, `whitelist.txt` and `flagged.txt` over the USB cable, so the SD card stays in the case. It runs at serial speed, about 11 KB a second (a 3 MB log takes about 4 minutes). **Clear log on scanner** then starts a fresh log; settings, lists and safe places are kept.
- **Drop files** copied from the SD card onto the page.

It shows:

- totals: sightings, devices, trackers, flagged devices, devices that would raise a following alert
- a sortable device table scored the same way as on the scanner (places, time near you, tracker signature), with filters
- a map of your route, your safe places, and where the selected device was seen, with its places circled
- the **maker** of each device where it can be told: from the Bluetooth company ID or service UUID (works even for random addresses, so an unnamed Garmin watch shows as Garmin), or from the MAC prefix for fixed addresses
- **Surveillance equipment** (Flock cameras, Raven detectors) as diamonds on the map, with a count and a filter
- **Busy places** (how many different devices were heard in each spot), **Replay** of a trip, and a **Makers** breakdown
- downloads: the log itself, the table as CSV, and sightings as GeoJSON or KML for Google Earth, QGIS or geojson.io

Maker names come from `docs/vendors.js`, which is in the repository: Bluetooth SIG company IDs and service UUIDs, and the IEEE MAC prefix list. To refresh it, download `oui.csv` from the IEEE in a browser (https://standards-oui.ieee.org/oui/oui.csv; the server refuses scripts) and run `python3 docs/tools/make_vendors.py path/to/oui.csv`, which also downloads the current Bluetooth SIG lists.

Your files are never uploaded. The map has an optional **Street map** switch (off by default) that loads OpenStreetMap tiles; turning it on lets OpenStreetMap see the area you are viewing.

The sample in `docs/sample` is made-up data, generated by `make_sample.py`. To run the viewer locally, serve the `docs` folder (`python3 -m http.server -d docs`) and open `http://localhost:8000/?sample`. GitHub Pages serves the same folder from `main`.

The USB copy uses commands on the scanner's serial port (115200 baud), which also work from any serial terminal: `ls`, `cat <path>`, `clearlog` and `version`. The desktop app also uses `put <path> <size>` (followed by exactly that many bytes) to replace `whitelist.txt`, `flagged.txt` or `zones.txt`; the scanner accepts no other paths and uses the new lists at once. USB mass storage isn't possible on this board: its USB port goes through a USB-to-serial chip, not the ESP32.

## Limitations

- **Rotating Bluetooth addresses.** AirTags and most phones change their Bluetooth MAC every 15 minutes or so. Each change looks like a new device, so its places and time nearby start over. In practice the phones of people traveling with you show up as a new device every drive, and usually stay under the 10-minute rule. Linking old and new addresses is planned.
- **WiFi sees access points only.** The scanner reads beacons and probe responses, so it catches routers and phone hotspots, not phones that are merely scanning. (Probe requests are read only from surveillance vendors' MAC prefixes, to catch Flock cameras.)
- **A short signature list.** Three tracker families today; anything else relies on the places and time rules.
- **It is a helper, not a guarantee.** Few or no alerts does not prove nobody is tracking you. If you believe you are in danger, contact local authorities or a support organization.

The scanner never connects to other devices. WiFi listening is passive; Bluetooth active scanning sends standard scan requests, as every phone does. Check local law before logging radio data.

## Project layout

```
src/
  main.cpp          setup and loop
  scanner.*         WiFi sniffer, channel hopping, BLE scans
  signatures.*      built-in tracker signatures (host-tested)
  position.*        GPS, current cell, places from movement
  zones.*           safe places: GPS circles and WiFi fingerprints
  tracker.*         device table, places, dwell, threat score
  alerts.*          alert checks, queue and actions
  buzzer.*          alert tones on the SPEAKER connector
  storage.* lists.* config.*   SD card files
  ui*.cpp           screens, status and tab bars, touch, backlight
app/                desktop app (Tauri 2): Rust backend in src-tauri, UI is docs/index.html
docs/
  index.html        log viewer (runs in the browser; GitHub Pages-ready) and the app's UI
  sample/           made-up sample log for the viewer
  ui-workflow.md    UI design notes
  images/           the diagrams and board photos in this README
test/host/          tests that run on a PC
```

## Acknowledgements

- [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI), [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino), [TinyGPSPlus](https://github.com/mikalhart/TinyGPSPlus)
- [SixCell](https://github.com/thatSFguy/SixCell) for S2 cell IDs on the microcontroller
- [DeFlock](https://deflock.me) and [Jon "GainSec" Gaines](https://github.com/GainSec) for public research on Flock and Raven devices
- The CYD community, [ESP32 Marauder for the CYD](https://github.com/Fr4nkFletcher/ESP32-Marauder-Cheap-Yellow-Display) for working display and touch settings, and the ideas in [Chasing Your Tail](https://github.com/ArgeliusLabs/Chasing-Your-Tail-NG) and [AirGuard](https://github.com/seemoo-lab/AirGuard)

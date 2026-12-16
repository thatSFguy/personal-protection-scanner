# Personal Protection Scanner

A pocket counter-surveillance scanner built on the ESP32 "Cheap Yellow Display" (CYD). It listens to WiFi and Bluetooth around you, tags each sighting with where you are, and alerts you when a device keeps turning up as you move: a phone, a hotspot or a tracking tag that seems to be following you.

![Three device screens in portrait: Home, Devices and a Tracker Nearby alert](docs/images/screens.svg)

## What it does

- **Watches WiFi and Bluetooth continuously.** The WiFi radio listens in promiscuous mode and hops channels 1-13; Bluetooth LE is scanned every few seconds.
- **Counts the places each device is seen in.** Places come from your own movement (a new place every 200 m by default), so a device seen at home, then at the store, then at the gym, stands out.
- **Recognizes tracking tags.** Apple Find My devices that are away from their owner (AirTag style), Tile, and Samsung Find devices, from public Bluetooth SIG identifiers.
- **Scores every device 0-100** from places, time near you and signature, and sorts the screen by it.
- **Alerts with one decision to make:** Dismiss, Watch or Ignore, right on the full-screen alert.
- **Knows your safe places.** Home, work and so on, recognized by GPS or by the WiFi access points around them, so the neighbors' devices never alert.
- **Logs everything to the SD card** as JSON lines with GPS position and an S2 cell ID ([SixCell](https://github.com/thatSFguy/SixCell)) for mapping later.

## How it works

![Architecture: WiFi, Bluetooth and GPS flow through scanner, signatures, position, tracker and alerts to the screen and SD card](docs/images/architecture.svg)

Every WiFi beacon and Bluetooth advertisement becomes a **sighting**. The tracker keeps one record per device: the places it was seen in, how long it has been near you, and whether it matches a known tracker signature. Each sighting updates the device's score and runs the alert checks.

### Places, not GPS jitter

![Places diagram: indoor GPS drift stays inside the Home safe place; a phone seen at places P1 to P3 raises a following alert; a cafe hotspot seen once does not](docs/images/places.svg)

GPS indoors is unreliable: during testing the fix wandered about 300 m in two minutes while the board sat on a desk. So a "place" is not simply a new GPS cell. A new place starts only when:

- you are at least **200 m** (adjustable) from the previous place,
- the fix has **6 or more satellites**, and
- you are **outside every safe place**.

A device seen in **3 places** (adjustable) raises a **Following** alert.

**Safe places** are saved from the device (Lists > Places > *Save this location*). Each one stores a GPS circle and a **WiFi fingerprint**: the 8 strongest fixed access points heard at that moment (randomized phone-hotspot addresses are skipped). You are "in" a safe place when GPS puts you inside its circle, or when enough of its access points were heard in the last 2 minutes. That works indoors, even with no GPS fix at all.

### Threat score

![Threat score chart: five example devices with stacked places, time-near-you and signature points, from a neighbor's router at 25 to an AirTag away from its owner at 100](docs/images/score.svg)

| Part | Points | How |
|---|---|---|
| Places seen | up to 50 | 50 × places ÷ the alert threshold (3) |
| Time near you | up to 25 | 25 × minutes ÷ the tracker minutes (10); restarts after a 3-minute gap |
| Signature | up to 25 | High confidence 25, Medium 15, Low 5 |

A score of 40 or more shows amber (watching) in the lists. The score orders the screens; the alerts come from the rules below.

### Alerts

![Alert flow: a sighting goes through flag, following and tracker checks to a full-screen alert, answered with Dismiss, Watch, Ignore or Flag](docs/images/alert-flow.svg)

| Alert | Fires when |
|---|---|
| **Flagged** | the MAC or name matches the flag list (camera vendors and names are preloaded) |
| **Following** | the device was seen in 3 or more places |
| **Tracker** | a High or Medium tracker signature stays near you for 10 minutes, or any tracker is seen in 2 or more places |

Only flag-list matches alert inside a safe place. One alert shows at a time; others queue behind it with a "+N more" note.

#### Built-in tracker signatures

| Signature | Match | Confidence |
|---|---|---|
| Find My tag, away from owner | Apple company ID `0x004C`, payload type `0x12` with the 25-byte key | High |
| Tile | 16-bit service UUID `0xFEED` or `0xFEEC` | Medium (Tiles advertise even with their owner) |
| Samsung Find | service data UUID `0xFD5A` | Low (Galaxy phones and watches send it too) |

## Hardware

- **2.8" ESP32-32E "Cheap Yellow Display"** with USB-C: ESP32, ILI9341 240×320 screen, resistive touch, microSD slot, RGB LED, speaker amplifier, BAT connector. The classic micro-USB ESP32-2432S028R uses the same display, touch and SD pins.
- **GPS module** with a UART at 9600 baud and an external patch antenna: GPS TX → **IO22**, GPS RX → **IO27** (optional; the firmware never sends to the GPS), plus power and GND
- **LiPo battery** on the BAT connector, with an inline power switch
- **microSD card** (FAT32) for settings, lists and the log

![The stock board with its connectors called out: SPEAKER, SPI header with IO27, the IO35 header, RGB LED, UART, BAT, BOOT and the SD slot](docs/images/hardware/board-original.jpg)

### Wiring the GPS

![The modded board: GPS module, GPS TX to IO22 at the RGB LED pad, GPS RX to IO27 on the SPI header, power switch, battery, and the attachment points for a buzzer and a vibration motor](docs/images/hardware/board-modded.jpg)

The GPS TX wire is soldered to the **RGB LED pad that carries IO22**, the GPS input [ESP32 Marauder for the CYD](https://github.com/Fr4nkFletcher/ESP32-Marauder-Cheap-Yellow-Display) uses, because this board first ran Marauder; the same wiring works for both firmwares. That LED channel flickers while GPS data arrives, so it isn't available for alert colors. The GPS RX wire goes to **IO27**, the CS pin of the SPI header.

![In the case: the LiPo battery over the back of the board and the GPS patch antenna in the lid](docs/images/hardware/in-case.jpg)

### Adding a buzzer or vibration motor (planned)

- **Buzzer:** plug a small speaker or passive buzzer into the **SPEAKER** connector. It is driven by the onboard amplifier, so no soldering is needed.
- **Vibration motor:** use **IO27**. Remove the GPS RX wire (the firmware never transmits to the GPS), then drive a coin motor through a small transistor or MOSFET module, because a GPIO can't supply the ~80 mA a motor draws. Power the module from the 3.3V and GND pins on the IO35 header.
- Avoid **IO35** for outputs (it is input-only) and **IO23, IO19, IO18** on the SPI header (shared with the SD card).

| Function | Pins |
|---|---|
| Display (HSPI) | MOSI 13, MISO 12, SCLK 14, CS 15, DC 2, backlight 21 |
| Touch (software SPI) | CS 33, MOSI 32, MISO 39, CLK 25 |
| GPS (UART2) | RX 22 (at the RGB LED pad), TX 27 (SPI header CS) |
| SD card (VSPI) | CS 5 |

Hold it in **portrait** with the GPS antenna at the top; landscape and both upside-down orientations are available in Settings.

## Build and flash

Requires [PlatformIO](https://platformio.org/).

```bash
git clone https://github.com/thatSFguy/personal-protection-scanner.git
cd personal-protection-scanner
pio run -t upload            # build and flash over USB
pio device monitor           # serial log at 115200 baud
```

TFT_eSPI is vendored in `lib/TFT_eSPI` with the CYD display settings in its `User_Setup.h`. NimBLE-Arduino, TinyGPSPlus and SixCell are fetched by PlatformIO.

The signature matcher has host tests that run without a board:

```bash
g++ -std=c++17 -I src test/host/test_signatures.cpp src/signatures.cpp -o /tmp/t && /tmp/t
```

## First run

1. **Touch calibration.** An orientation without a saved calibration asks you to tap an arrow in each corner. Redo it any time with Settings > Touch > *Calibrate*.
2. **Save your safe places.** At home: Lists > Places > *+ Save this location*. Tap the name to cycle Home / Work / School / Family / Friend / Gym / Other, and tap the size to set the radius.
3. **Ignore your own devices.** Open one from Devices and tap *Ignore*, or tap *Ignore* when it alerts.

The **BOOT** button turns the screen off and on; scanning continues, and an alert wakes the screen.

## Settings

| Setting | Default | Range |
|---|---|---|
| Place every m | 200 | 100-1000 |
| Alert places | 3 | 2-20 |
| Tracker min | 10 | 2-60 |
| Brightness % | 100 | 10-100 |
| BLE every s | 5 | 2-30 |
| WiFi hop ms | 500 | 100-5000 |
| Screen | Portrait | Portrait, Landscape, Portrait 180, Landscape 180 |

## Files on the SD card

| File | Contents |
|---|---|
| `devices.jsonl` | one line per sighting when a device enters a new cell: `{"mac","name","rssi","type","channel","lat","lon","cell","sig","ts"}` |
| `config.txt` | the settings above, plus `cellLevel` (S2 level for the log, default 18 ≈ 35 m) and `maxDevices` |
| `whitelist.txt` | ignored MACs |
| `flagged.txt` | MAC and name prefixes that always alert (created with camera vendor defaults) |
| `zones.txt` | safe places: `name,lat,lon,radiusM,bssid;bssid;...` |
| `touch.txt` | touch calibration per orientation |

`ts` is seconds since boot. `cell` is a [SixCell](https://github.com/thatSFguy/SixCell) text ID, the same cell Google's S2 library gives, so logs can be mapped with any S2 tool.

## Limitations

- **Rotating Bluetooth addresses.** AirTags and most phones change their Bluetooth MAC every 15 minutes or so. Each change looks like a new device, so its places and time nearby start over. Linking old and new addresses is planned.
- **WiFi sees access points only.** The scanner reads beacons and probe responses, so it catches routers and phone hotspots, not phones that are merely scanning.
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
  storage.* lists.* config.*   SD card files
  ui*.cpp           screens, status and tab bars, touch, backlight
docs/
  ui-workflow.md    UI design notes
  images/           the diagrams in this README
test/host/          tests that run on a PC
```

## Acknowledgements

- [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI), [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino), [TinyGPSPlus](https://github.com/mikalhart/TinyGPSPlus)
- [SixCell](https://github.com/thatSFguy/SixCell) for S2 cell IDs on the microcontroller
- The CYD community, [ESP32 Marauder for the CYD](https://github.com/Fr4nkFletcher/ESP32-Marauder-Cheap-Yellow-Display) for working display and touch settings, and the ideas in [Chasing Your Tail](https://github.com/ArgeliusLabs/Chasing-Your-Tail-NG) and [AirGuard](https://github.com/seemoo-lab/AirGuard)

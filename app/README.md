# Protection Scanner desktop app

A desktop companion for the scanner, for Windows, macOS and Linux, built with [Tauri 2](https://tauri.app).

![The desktop app with the sample data](../docs/images/app/main.png)

How to install it and what it does, with more screenshots: [Desktop app in the main README](../README.md#desktop-app). This page covers building it.

- **Copy from scanner** over the USB cable, without taking out the SD card (native serial: works on every OS, no Chrome needed). When you plug the scanner in, the app offers to copy.
- **Your personal record:** every copy is added to a local SQLite database. Copying the same log again adds nothing, so you can copy whenever you like and clear the scanner afterwards.
- **Browse the record:** everything, the last 7 or 30 days, or one day, with the same table, map, scoring and maker names as the web viewer.
- **History:** each device's days in your record, first time ever seen, and the filters **New to you** and **Regulars** (3+ days).
- **Labels and notes:** Mine, Household and Neighbor hide a device and stop scoring it; Suspicious always scores High.
- **Scanner → Lists:** edit the ignore list, flag list and safe places and send them to the scanner. The app first checks that the scanner's lists haven't changed since it read them, so taps on the scanner are never overwritten.
- **Scanner → Firmware:** install the firmware that comes with the app, or a .bin file, over USB (espflash). The SD card, settings and lists are kept.
- **Map:** Replay a trip, Busy places (devices per spot), and a Makers breakdown. Street tiles go through a local cache (30 days); an Offline switch uses only saved tiles.
- Nothing leaves your computer except street-map tiles, and only when Street map is on.

The interface is the web viewer itself, [`docs/index.html`](../docs/index.html): when it runs inside the app it switches on the app features, so the two never drift apart.

## Where your data lives

`record.sqlite` in the app's data folder:

| OS | Folder |
|---|---|
| Linux | `~/.local/share/io.github.thatsfguy.protection-scanner/` |
| Windows | `%APPDATA%\io.github.thatsfguy.protection-scanner\` |
| macOS | `~/Library/Application Support/io.github.thatsfguy.protection-scanner/` |

Back it up by copying that file while the app is closed.

## Build

Once per machine:

1. Rust: https://rustup.rs
2. Linux only, the system libraries (Debian/Ubuntu):
   ```
   sudo apt install libwebkit2gtk-4.1-dev libayatana-appindicator3-dev librsvg2-dev libudev-dev libssl-dev pkg-config build-essential
   ```
3. The Tauri CLI: `cargo install tauri-cli --version "^2" --locked`

Then, from `app/`:

```
cargo tauri dev      # run it
cargo tauri build    # installers in src-tauri/target/release/bundle/
```

Optional, before building:
- Refresh maker names with `python3 docs/tools/make_vendors.py path/to/oui.csv` (see the main README); the committed `docs/vendors.js` works as is.
- `python3 tools/bundle_firmware.py` (needs PlatformIO) to bundle the scanner firmware for both boards (CYD and XIAO ESP32-S3), so the app can install it. The app reads which chip each image is for and only writes the one that matches the board plugged in.

Tests: `cargo test --manifest-path src-tauri/Cargo.toml`. To try the flasher without the UI: `cargo run --manifest-path src-tauri/Cargo.toml --example flash -- <port> src-tauri/firmware/<image>.bin`.

## Releases

Pushing a tag like `app-v0.1.0` runs [`.github/workflows/app.yml`](../.github/workflows/app.yml), which builds the firmware once and then installers for all three systems with it bundled, and attaches them to a draft GitHub release named after the app version. "Run workflow" on GitHub (or `gh workflow run app.yml -f platform=windows`) builds just one system. They are unsigned for now: on macOS right-click the app and choose Open the first time; on Windows choose More info, then Run anyway.

## Icon

`tools/make_icon.py` draws the icon and writes every size into `src-tauri/icons/`.

## Not done yet

- **Auto-update.** Tauri's updater downloads new versions from the releases page, which a private repository doesn't allow; it also needs an update-signing key kept as a repository secret. Worth adding once the repository is public.
- **Code signing.** Without it, macOS blocks the app until you right-click it and choose Open, and Windows shows a SmartScreen warning. Signing needs an Apple Developer account ($99 a year) and a Windows code-signing certificate.
- **Very large records** are analyzed in the page, so "all" gets slow past about 1.5 million sightings; the app then opens with the last 30 days. Record-wide facts (days seen, first seen, history) already come from SQL.

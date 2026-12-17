# Protection Scanner desktop app

A desktop companion for the scanner, for Windows, macOS and Linux, built with [Tauri 2](https://tauri.app).

- **Copy from scanner** over the USB cable, without taking out the SD card (native serial: works on every OS, no Chrome needed).
- **Your personal record:** every copy is added to a local SQLite database. Copying the same log again adds nothing, so you can copy whenever you like and clear the scanner afterwards.
- **Browse the record:** everything at once, or one day at a time, with the same table, map, scoring and maker names as the web viewer.
- Nothing leaves your computer. Street-map tiles from OpenStreetMap are off until you turn them on.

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

Optional: `python3 docs/tools/make_vendors.py` first, for maker names (see the main README).

Tests for the record database: `cargo test --manifest-path src-tauri/Cargo.toml`.

## Releases

Pushing a tag like `app-v0.1.0` runs [`.github/workflows/app.yml`](../.github/workflows/app.yml), which builds installers for all three systems and attaches them to a draft GitHub release. They are unsigned for now: on macOS right-click the app and choose Open the first time; on Windows choose More info, then Run anyway.

## Icon

`tools/make_icon.py` draws the icon and writes every size into `src-tauri/icons/`.

## Plan

1. **Now:** native USB copy and clear, the SQLite record with duplicate-free import, the library picker, icons, installers from CI.
2. **History:** per-device history across all imports (first and last seen ever, days seen), tags (mine, household, watch) and notes, a "seen before?" view, offering to import when the scanner is plugged in, analysis moved into Rust/SQL for large records.
3. **Scanner management:** a firmware command to write files, so ignore lists, flags and safe places can be edited in the app and sent to the scanner; flashing firmware from the app with `espflash`.
4. **Polish:** offline map tiles, trip replay, density map, maker breakdown, auto-update, code signing.

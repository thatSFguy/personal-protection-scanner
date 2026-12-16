# UI and workflow (v1 design)

Display: **portrait 240x320 by default** (the GPS antenna is at the top of the board), or landscape 320x240; Settings > Screen cycles Portrait / Landscape / Portrait 180 / Landscape 180. Every screen lays itself out for the current width. Resistive touch. Library: TFT_eSPI with sprites (no LVGL: flash is already at about 85%, and the CYD scanners we reviewed are all hand-drawn with TFT_eSPI).

## Use case

You carry the device walking or in a car, glance at it now and then, and it gets your attention when something needs a decision. Every common action takes at most 2 taps.

## Color language

- Green: all clear
- Amber: watching (score rising, or a device you marked Watch)
- Red: alert (following, or flagged)
- Blue/gray: information and inactive elements

## Layout frame

```
+--------------------------------------------------------------+
| GPS 7sat  G18:3F2A..  SD  ||||  12:04        [status bar 20] |
+--------------------------------------------------------------+
|                                                              |
|                     content (320 x 180)                      |
|                                                              |
+--------------------------------------------------------------+
|   HOME    |  DEVICES  |   LISTS   |  SETTINGS  [tab bar 40]  |
+--------------------------------------------------------------+
```

## Screens

1. **Home**: a big status tile on the left (ALL CLEAR / WATCHING / ALERT, in its color), with WiFi and BLE counts and a scan activity indicator. On the right, the top 3 devices by threat score, each a tappable row.
2. **Devices**: a list sorted by score, with filter chips (All / WiFi / BLE / Watch). Each row shows type, name or MAC, vendor, RSSI, places seen and time nearby. Tap a row for its detail. Page with up/down buttons (no swipes on resistive touch).
3. **Device detail** (opens on top of the tab bar): MAC, vendor, name, RSSI, cells seen, first and last seen, and the reasons behind the score. Actions: Ignore / Watch / Flag / Back. Later: Hunt mode (warmer/colder).
4. **Alert** (full screen, opens over anything): a header in the alert color, a summary of the device and the reason, and a "+N MORE" chip if more alerts are queued. Actions: Dismiss / Watch / Ignore. After an action it returns to the previous screen.
5. **Lists**: Ignored (whitelist), Flags and Places tabs. Removing an item shows a 6-second UNDO strip. Places: "+ Save this location" stores GPS and a WiFi fingerprint; tap a name to cycle preset names (Home, Work, School, Family, Friend, Gym, Other), tap the size to cycle the radius.
6. **Settings**: cell level (shown as a size in meters), following threshold, dwell threshold, scan timing, brightness, touch calibration, screen timeout (Sleep after), buzzer (Off / Low / High, off by default), clear log.

## Alert life cycle

A device is seen and its score rises; when the score passes the threshold, an **alert** fires and you choose:
- **Dismiss**: it can alert again after N more places
- **Watch**: it stays amber, with no full-screen alert unless it escalates
- **Ignore** (whitelist): silenced permanently
- **Flag**: alerts immediately, anywhere, every time

## Threat score (inputs)

- Distinct places seen: SixCell cells at the chosen level, with neighboring cells merged so jitter across a cell edge doesn't count
- Dwell time: how long the device has stayed nearby (works without GPS or when standing still)
- Signature match: known surveillance OUIs, names and service UUIDs, each with a confidence grade (our own list, built from public OUI data rather than copied GPL tables)

## Hardware extras (later, optional)

- Buzzer on alert (off by default): three rising beeps for a tracker, two beeps for following, two long tones for a flagged device. No RGB LED alerts on this board: its IO22 channel carries GPS data.
- BOOT button: short press toggles the screen off (scanning continues).
- Screen timeout: Settings > Sleep after (default 1 min, or Never) turns the backlight off with no touch; a tap, BOOT or a new alert wakes it, and the waking tap is not passed to the screen.

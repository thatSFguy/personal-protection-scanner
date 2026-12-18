Firmware images bundled with the app go here (merged .bin files).
One per board (cyd, xiao); the app writes the one whose chip matches the
board that is plugged in. The release workflow builds them; see app/tools/bundle_firmware.py.

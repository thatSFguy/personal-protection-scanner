#!/usr/bin/env python3
"""Build the scanner firmware and put a merged image in app/src-tauri/firmware/ for the app to
bundle. A merged image (bootloader, partition table, boot_app0, app) is written at 0x0, so it
also sets up a board that ran something else before, such as Marauder.

Usage: python3 app/tools/bundle_firmware.py   (needs PlatformIO)
"""
import glob
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ENV = "esp32-2432s028r"
OUT_DIR = os.path.join(ROOT, "app", "src-tauri", "firmware")
PIO_HOME = os.environ.get("PLATFORMIO_CORE_DIR", os.path.expanduser("~/.platformio"))


def find_pio():
    for p in (shutil.which("pio"), shutil.which("platformio"), os.path.join(PIO_HOME, "penv", "bin", "pio")):
        if p and os.path.exists(p):
            return p
    sys.exit("PlatformIO not found: install it (pip install platformio)")


def main():
    pio = find_pio()
    subprocess.run([pio, "run", "-e", ENV], cwd=ROOT, check=True)
    build = os.path.join(ROOT, ".pio", "build", ENV)
    version = re.search(r'#define FW_VERSION "([^"]+)"', open(os.path.join(ROOT, "src", "config.h")).read()).group(1)
    boot_app0 = os.path.join(PIO_HOME, "packages", "framework-arduinoespressif32", "tools", "partitions", "boot_app0.bin")
    os.makedirs(OUT_DIR, exist_ok=True)
    for old in glob.glob(os.path.join(OUT_DIR, "*.bin")):
        os.remove(old)
    out = os.path.join(OUT_DIR, f"protection-scanner-{version}.bin")
    # esptool from PlatformIO's own package, run in PlatformIO's Python
    subprocess.run([pio, "pkg", "exec", "--package", "tool-esptoolpy", "--", "esptool.py", "--chip", "esp32", "merge_bin",
                    "-o", out, "--flash_mode", "dio", "--flash_freq", "40m", "--flash_size", "4MB",
                    "0x1000", os.path.join(build, "bootloader.bin"),
                    "0x8000", os.path.join(build, "partitions.bin"),
                    "0xe000", boot_app0,
                    "0x10000", os.path.join(build, "firmware.bin")], cwd=ROOT, check=True)
    print(f"wrote {out} ({os.path.getsize(out) // 1024} KB)")


if __name__ == "__main__":
    main()

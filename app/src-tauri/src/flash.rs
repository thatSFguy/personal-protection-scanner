//! Install firmware on the scanner with espflash, so nobody needs PlatformIO.
//!
//! Two kinds of image are accepted:
//! - a merged image (bootloader, partition table, app) written at 0x0. On the ESP32 (CYD) it
//!   starts with 0xFF padding and has the bootloader at 0x1000; on the ESP32-S3 (XIAO) the
//!   bootloader is at 0x0. The app bundles one of these per board.
//! - an app image (PlatformIO's firmware.bin) written at 0x10000: it starts with 0xE9.
//!
//! Every image header names its chip, so firmware for the other board is refused before
//! anything is written.

use espflash::connection::{Connection, ResetAfterOperation, ResetBeforeOperation};
use espflash::flasher::Flasher;
use espflash::target::{Chip, ProgressCallbacks};
use serialport::{SerialPortType, UsbPortInfo};

/// Progress: stage ("connecting", "writing", "verifying", "restarting"), done, total
pub type Progress<'a> = &'a mut dyn FnMut(&'static str, usize, usize);

struct Report<'a> {
    progress: Progress<'a>,
    total: usize,
    last: usize,
}

impl ProgressCallbacks for Report<'_> {
    fn init(&mut self, _addr: u32, total: usize) {
        self.total = total;
        self.last = 0;
        (self.progress)("writing", 0, total);
    }
    fn update(&mut self, current: usize) {
        // About 100 updates for the whole image
        if current >= self.last + self.total / 100 || current == self.total {
            self.last = current;
            (self.progress)("writing", current, self.total);
        }
    }
    fn verifying(&mut self) {
        (self.progress)("verifying", self.total, self.total);
    }
    fn finish(&mut self, _skipped: bool) {}
}

/// Which board a chip is in this project
pub fn board_name(chip: Chip) -> &'static str {
    match chip {
        Chip::Esp32 => "CYD (ESP32)",
        Chip::Esp32s3 => "XIAO ESP32-S3",
        _ => "an unsupported board",
    }
}

/// The chip an image header was built for (chip ID at byte 12 of the ESP image header)
fn header_chip(data: &[u8], at: usize) -> Option<Chip> {
    let id = u16::from_le_bytes([*data.get(at + 12)?, *data.get(at + 13)?]);
    match id {
        0x0000 => Some(Chip::Esp32),
        0x0009 => Some(Chip::Esp32s3),
        _ => None,
    }
}

/// Where an image goes and which chip it is for, or why it can't be used
pub fn image_info(data: &[u8]) -> Result<(u32, Chip), String> {
    if data.len() < 0x1000 + 0x100 {
        return Err("That file is too small to be firmware.".to_string());
    }
    if data.len() > 8 * 1024 * 1024 {
        return Err("That file is bigger than the scanner's flash.".to_string());
    }
    let partitions_ok = data.len() > 0x8002 && data[0x8000] == 0xAA && data[0x8001] == 0x50;
    let (addr, header) = if data[0] == 0xFF && data[0x1000] == 0xE9 && partitions_ok {
        (0, 0x1000) // ESP32 merged image
    } else if data[0] == 0xE9 && partitions_ok {
        (0, 0) // ESP32-S3 merged image: bootloader at 0x0
    } else if data[0] == 0xE9 {
        (0x10000, 0) // app image
    } else {
        return Err("That doesn't look like ESP32 firmware (expected a merged image or firmware.bin).".to_string());
    };
    let chip = header_chip(data, header).ok_or("That firmware is for a chip this app doesn't support.")?;
    if chip == Chip::Esp32 && data.len() > 4 * 1024 * 1024 {
        return Err("That file is bigger than the CYD's 4 MB flash.".to_string());
    }
    Ok((addr, chip))
}

/// Write the image that fits the connected board. `images` can hold one per board (the bundled
/// firmware) or a single file the user picked; one for the wrong board is refused.
pub fn flash(port: &str, images: &[Vec<u8>], progress: Progress) -> Result<String, String> {
    let mut checked = Vec::new();
    for data in images {
        let (addr, chip) = image_info(data)?;
        checked.push((addr, chip, data));
    }
    let size = checked.iter().map(|c| c.2.len()).max().unwrap_or(0);
    let info = serialport::available_ports()
        .map_err(|e| e.to_string())?
        .into_iter()
        .find(|p| p.port_name == port)
        .map(|p| match p.port_type {
            SerialPortType::UsbPort(u) => u,
            _ => UsbPortInfo { vid: 0, pid: 0, serial_number: None, manufacturer: None, product: None },
        })
        .ok_or_else(|| format!("{port} is gone. Is the scanner still plugged in?"))?;
    progress("connecting", 0, size);
    let serial = serialport::new(port, 115_200)
        .flow_control(serialport::FlowControl::None)
        .open_native()
        .map_err(|e| format!("Couldn't open {port}: {e}. Close anything else using it."))?;
    let connection = Connection::new(
        serial,
        info,
        ResetAfterOperation::HardReset,
        ResetBeforeOperation::DefaultReset,
        460_800,
    );
    let mut flasher = Flasher::connect(connection, true, true, false, None, Some(460_800))
        .map_err(|e| format!("Couldn't reach the scanner's bootloader: {e}. Hold BOOT while plugging it in and try again."))?;
    let chip = flasher.chip();
    if chip != Chip::Esp32 && chip != Chip::Esp32s3 {
        return Err(format!("This is an {chip}, not a scanner (CYD or XIAO ESP32-S3). Nothing was written."));
    }
    let Some(&(addr, _, data)) = checked.iter().find(|c| c.1 == chip) else {
        let for_board = checked.first().map(|c| board_name(c.1)).unwrap_or("another board");
        let _ = flasher.connection().reset_after(true, chip); // back to its own firmware
        return Err(format!(
            "This firmware is for the {for_board}, but the scanner is a {}. Nothing was written.",
            board_name(chip)
        ));
    };
    let mut report = Report { progress, total: data.len(), last: 0 };
    flasher
        .write_bin_to_flash(addr, data, &mut report)
        .map_err(|e| format!("Writing failed: {e}. Try again; the scanner can always be reflashed."))?;
    (report.progress)("restarting", data.len(), data.len());
    flasher
        .connection()
        .reset_after(true, chip)
        .map_err(|e| format!("Written, but the restart failed ({e}). Unplug and replug the scanner."))?;
    Ok(format!("Firmware written at 0x{addr:x} ({} KB). The scanner is restarting.", data.len() / 1024))
}

#[cfg(test)]
mod tests {
    use super::image_info;
    use espflash::target::Chip;

    #[test]
    fn kinds() {
        let mut app = vec![0u8; 0x2000];
        app[0] = 0xE9;
        assert_eq!(image_info(&app), Ok((0x10000, Chip::Esp32)));
        app[12] = 0x09;
        assert_eq!(image_info(&app), Ok((0x10000, Chip::Esp32s3)));
        let mut merged = vec![0xFFu8; 0x9000];
        merged[0x1000] = 0xE9;
        merged[0x100C] = 0;
        merged[0x100D] = 0;
        merged[0x8000] = 0xAA;
        merged[0x8001] = 0x50;
        assert_eq!(image_info(&merged), Ok((0, Chip::Esp32)));
        let mut s3 = vec![0u8; 0x9000];
        s3[0] = 0xE9;
        s3[12] = 0x09;
        s3[0x8000] = 0xAA;
        s3[0x8001] = 0x50;
        assert_eq!(image_info(&s3), Ok((0, Chip::Esp32s3)));
        let mut c3 = app.clone();
        c3[12] = 0x05;
        assert!(image_info(&c3).is_err());
        assert!(image_info(&vec![0u8; 0x2000]).is_err());
        assert!(image_info(&[0xE9; 10]).is_err());
    }
}

//! Install firmware on the scanner with espflash, so nobody needs PlatformIO.
//!
//! Two kinds of image are accepted:
//! - a merged image (bootloader, partition table, app) written at 0x0: it starts with 0xFF
//!   padding and has the bootloader at 0x1000. The app bundles one of these.
//! - an app image (PlatformIO's firmware.bin) written at 0x10000: it starts with 0xE9.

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

/// Where an image goes, or why it can't be used
pub fn image_address(data: &[u8]) -> Result<u32, String> {
    if data.len() < 0x1000 + 0x100 {
        return Err("That file is too small to be firmware.".to_string());
    }
    if data.len() > 4 * 1024 * 1024 {
        return Err("That file is bigger than the scanner's 4 MB flash.".to_string());
    }
    if data[0] == 0xE9 {
        return Ok(0x10000);
    }
    let partitions_ok = data.len() > 0x8002 && data[0x8000] == 0xAA && data[0x8001] == 0x50;
    if data[0] == 0xFF && data[0x1000] == 0xE9 && partitions_ok {
        return Ok(0);
    }
    Err("That doesn't look like ESP32 firmware (expected a merged image or firmware.bin).".to_string())
}

pub fn flash(port: &str, data: &[u8], progress: Progress) -> Result<String, String> {
    let addr = image_address(data)?;
    let info = serialport::available_ports()
        .map_err(|e| e.to_string())?
        .into_iter()
        .find(|p| p.port_name == port)
        .map(|p| match p.port_type {
            SerialPortType::UsbPort(u) => u,
            _ => UsbPortInfo { vid: 0, pid: 0, serial_number: None, manufacturer: None, product: None },
        })
        .ok_or_else(|| format!("{port} is gone. Is the scanner still plugged in?"))?;
    progress("connecting", 0, data.len());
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
    if chip != Chip::Esp32 {
        return Err(format!("This is an {chip}, not the scanner's ESP32. Nothing was written."));
    }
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
    use super::image_address;

    #[test]
    fn kinds() {
        let mut app = vec![0u8; 0x2000];
        app[0] = 0xE9;
        assert_eq!(image_address(&app), Ok(0x10000));
        let mut merged = vec![0xFFu8; 0x9000];
        merged[0x1000] = 0xE9;
        merged[0x8000] = 0xAA;
        merged[0x8001] = 0x50;
        assert_eq!(image_address(&merged), Ok(0));
        assert!(image_address(&vec![0u8; 0x2000]).is_err());
        assert!(image_address(&[0xE9; 10]).is_err());
    }
}

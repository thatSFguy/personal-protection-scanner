//! Talk to the scanner over its USB serial port.
//!
//! The firmware answers three commands at 115200 baud (see src/storage.cpp):
//!   ls           -> "FILE <name> <size>" lines, then "-----LS END-----"
//!   cat <path>   -> "-----BEGIN <path> <size>-----\n" <bytes> "\n-----END <path>-----"
//!   clearlog     -> "-----CLEARED-----"
//!   version      -> "-----VERSION v0.6-----"            (newer firmware only)
//!   put <path> <size> -> "-----PUT READY-----", then the app sends <size> raw bytes,
//!                   -> "-----PUT OK <path>-----" or "-----PUT FAIL <reason>-----"
//! Debug output (GPS sentences, alerts) is mixed in between answers, so replies are found by
//! their markers.

use serde::Serialize;
use std::collections::BTreeMap;
use std::io::{ErrorKind, Read, Write};
use std::time::{Duration, Instant};
use tauri::{AppHandle, Emitter};

#[derive(Serialize)]
pub struct PortInfo {
    pub name: String,
    pub label: String,
    /// A USB serial chip used by ESP32 boards (CH340, CP210x, FTDI, ESP32-S3 native)
    pub likely: bool,
}

pub fn list_ports() -> Result<Vec<PortInfo>, String> {
    let ports = serialport::available_ports().map_err(|e| e.to_string())?;
    Ok(ports
        .into_iter()
        .map(|p| {
            let (label, likely) = match &p.port_type {
                serialport::SerialPortType::UsbPort(u) => {
                    let product = u.product.clone().unwrap_or_else(|| "USB serial".to_string());
                    let likely = matches!(u.vid, 0x1a86 | 0x10c4 | 0x0403 | 0x303a);
                    (format!("{product} ({:04x}:{:04x})", u.vid, u.pid), likely)
                }
                _ => ("serial port".to_string(), false),
            };
            PortInfo { name: p.port_name, label, likely }
        })
        .collect())
}

#[derive(Serialize, Clone)]
struct Progress<'a> {
    path: &'a str,
    got: usize,
    size: usize,
}

/// Files copied from the scanner: path -> contents
#[derive(Serialize)]
pub struct Copied {
    pub files: BTreeMap<String, String>,
    /// Firmware version, when the firmware answers `version`
    pub version: Option<String>,
}

struct Scanner {
    port: Box<dyn serialport::SerialPort>,
    buf: Vec<u8>,
}

fn find(hay: &[u8], needle: &[u8], from: usize) -> Option<usize> {
    if needle.is_empty() || hay.len() < needle.len() || from > hay.len() - needle.len() {
        return None;
    }
    (from..=hay.len() - needle.len()).find(|&i| &hay[i..i + needle.len()] == needle)
}

impl Scanner {
    fn open(name: &str) -> Result<Self, String> {
        // DTR/RTS low: on most ESP32 boards raising them resets the chip
        let mut port = serialport::new(name, 115_200)
            .timeout(Duration::from_millis(200))
            .dtr_on_open(false)
            .open()
            .map_err(|e| format!("Couldn't open {name}: {e}. Is a serial monitor still using it?"))?;
        let _ = port.write_request_to_send(false);
        Ok(Scanner { port, buf: Vec::new() })
    }

    fn send(&mut self, line: &str) -> Result<(), String> {
        self.port.write_all(format!("{line}\n").as_bytes()).map_err(|e| e.to_string())?;
        self.port.flush().map_err(|e| e.to_string())
    }

    /// Read until `marker` appears at or after `from`; returns its index
    fn wait(&mut self, marker: &[u8], from: usize, timeout: Duration, mut tick: impl FnMut(usize)) -> Result<Option<usize>, String> {
        let end = Instant::now() + timeout;
        let mut chunk = [0u8; 16384];
        loop {
            if let Some(i) = find(&self.buf, marker, from) {
                return Ok(Some(i));
            }
            if Instant::now() > end {
                return Ok(None);
            }
            match self.port.read(&mut chunk) {
                Ok(n) => self.buf.extend_from_slice(&chunk[..n]),
                Err(e) if e.kind() == ErrorKind::TimedOut => {}
                Err(e) => return Err(format!("The scanner was disconnected ({e})")),
            }
            tick(self.buf.len());
        }
    }

    fn list(&mut self) -> Result<BTreeMap<String, usize>, String> {
        // Opening the port can restart the board: keep asking until it answers
        for _ in 0..12 {
            let from = self.buf.len();
            self.send("ls")?;
            if let Some(i) = self.wait(b"-----LS END-----", from, Duration::from_millis(2500), |_| {})? {
                let text = String::from_utf8_lossy(&self.buf[from..i]).to_string();
                let mut files = BTreeMap::new();
                for line in text.lines() {
                    let mut parts = line.trim().split_whitespace();
                    if parts.next() != Some("FILE") {
                        continue;
                    }
                    if let (Some(name), Some(size)) = (parts.next(), parts.next()) {
                        let path = format!("/{}", name.trim_start_matches('/'));
                        files.insert(path, size.parse().unwrap_or(0));
                    }
                }
                self.buf.clear();
                return Ok(files);
            }
        }
        Err("The scanner didn't answer. Check that it runs firmware v0.6 or later.".to_string())
    }

    /// Wait for a reply line "-----<prefix>...-----" and return what follows the prefix
    fn answer(&mut self, prefix: &str, timeout: Duration) -> Result<Option<String>, String> {
        let Some(i) = self.wait(prefix.as_bytes(), 0, timeout, |_| {})? else {
            return Ok(None);
        };
        let Some(nl) = self.wait(b"\n", i, Duration::from_millis(500), |_| {})? else {
            return Ok(None);
        };
        let text = String::from_utf8_lossy(&self.buf[i + prefix.len()..nl]).to_string();
        Ok(Some(text.trim().trim_end_matches('-').trim().to_string()))
    }

    fn version(&mut self) -> Result<Option<String>, String> {
        self.buf.clear();
        self.send("version")?;
        let v = self.answer("-----VERSION ", Duration::from_millis(1500))?;
        self.buf.clear();
        Ok(v)
    }

    fn put(&mut self, path: &str, data: &[u8]) -> Result<(), String> {
        self.buf.clear();
        self.send(&format!("put {path} {}", data.len()))?;
        match self.answer("-----PUT ", Duration::from_secs(5))? {
            None => return Err("The scanner didn't answer. Update its firmware to send lists.".to_string()),
            Some(a) if a == "READY" => {}
            Some(a) => return Err(format!("The scanner refused {path}: {a}")),
        }
        self.buf.clear();
        self.port.write_all(data).map_err(|e| e.to_string())?;
        self.port.flush().map_err(|e| e.to_string())?;
        let reply = self.answer("-----PUT ", Duration::from_secs(8 + (data.len() / 8000) as u64))?;
        self.buf.clear();
        match reply {
            Some(a) if a.starts_with("OK") => Ok(()),
            Some(a) => Err(format!("Sending {path} failed: {a}")),
            None => Err(format!("Sending {path} timed out")),
        }
    }

    fn cat_quiet(&mut self, path: &str, size: usize) -> Result<String, String> {
        self.cat_with(path, size, &mut |_, _| {})
    }

    fn cat(&mut self, path: &str, size: usize, app: &AppHandle) -> Result<String, String> {
        self.cat_with(path, size, &mut |got, size| {
            let _ = app.emit("scanner-progress", Progress { path, got, size });
        })
    }

    fn cat_with(&mut self, path: &str, size: usize, report: &mut dyn FnMut(usize, usize)) -> Result<String, String> {
        self.buf.clear();
        self.send(&format!("cat {path}"))?;
        let begin = format!("-----BEGIN {path}");
        let b = self
            .wait(begin.as_bytes(), 0, Duration::from_secs(5), |_| {})?
            .ok_or_else(|| format!("No answer for {path}"))?;
        let start = match find(&self.buf, b"\n", b) {
            Some(nl) => nl + 1,
            None => {
                self.wait(b"\n", b, Duration::from_secs(2), |_| {})?.ok_or("Bad answer")? + 1
            }
        };
        let end_marker = format!("\n-----END {path}-----");
        // About 11 KB/s at 115200 baud, plus margin
        let timeout = Duration::from_secs(30 + (size / 4000) as u64);
        let mut last = Instant::now();
        let end = self
            .wait(end_marker.as_bytes(), start, timeout, |len| {
                if last.elapsed() > Duration::from_millis(250) {
                    last = Instant::now();
                    report(len.saturating_sub(start), size);
                }
            })?
            .ok_or_else(|| format!("Copying {path} timed out"))?;
        let text = String::from_utf8_lossy(&self.buf[start..end]).to_string();
        self.buf.clear();
        Ok(text)
    }
}

/// The files the app uses, by their path on the card
pub const WANTED: [&str; 4] = ["/devices.jsonl", "/zones.txt", "/whitelist.txt", "/flagged.txt"];

pub fn copy_all(app: &AppHandle, port: &str) -> Result<Copied, String> {
    let mut s = Scanner::open(port)?;
    let listing = s.list()?;
    let version = s.version()?;
    let mut files = BTreeMap::new();
    for path in WANTED {
        if let Some(&size) = listing.get(path) {
            files.insert(path.to_string(), s.cat(path, size, app)?);
        }
    }
    if !files.contains_key("/devices.jsonl") {
        return Err("The scanner has no devices.jsonl yet.".to_string());
    }
    Ok(Copied { files, version })
}

pub fn clear_log(port: &str) -> Result<bool, String> {
    let mut s = Scanner::open(port)?;
    s.list()?; // make sure it's awake and answering
    s.send("clearlog")?;
    Ok(s.wait(b"-----CLEARED-----", 0, Duration::from_secs(8), |_| {})?.is_some())
}

/// Files the app may replace on the scanner (the firmware accepts only these)
pub const SENDABLE: [&str; 3] = ["/whitelist.txt", "/flagged.txt", "/zones.txt"];

pub fn send_files(port: &str, files: &BTreeMap<String, String>) -> Result<Option<String>, String> {
    let mut s = Scanner::open(port)?;
    s.list()?;
    let version = s.version()?;
    for (path, text) in files {
        if !SENDABLE.contains(&path.as_str()) {
            return Err(format!("{path} can't be sent"));
        }
        if text.len() > 32768 {
            return Err(format!("{path} is too big for the scanner (32 KB at most)"));
        }
        s.put(path, text.as_bytes())?;
    }
    Ok(version)
}

pub fn version(port: &str) -> Result<Option<String>, String> {
    let mut s = Scanner::open(port)?;
    s.list()?;
    s.version()
}

/// Just the list files, for editing (quick: they are small)
pub fn read_lists(port: &str) -> Result<Copied, String> {
    let mut s = Scanner::open(port)?;
    let listing = s.list()?;
    let version = s.version()?;
    let mut files = BTreeMap::new();
    for path in SENDABLE {
        if let Some(&size) = listing.get(path) {
            files.insert(path.to_string(), s.cat_quiet(path, size)?);
        }
    }
    Ok(Copied { files, version })
}

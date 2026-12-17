//! Notice when the scanner is plugged in, so the app can offer to copy its log.

use serde::Serialize;
use std::collections::HashSet;
use std::time::Duration;
use tauri::{AppHandle, Emitter};

#[derive(Serialize, Clone)]
struct Plugged {
    port: String,
    label: String,
}

pub fn start(app: AppHandle) {
    std::thread::spawn(move || {
        // Ports present at start-up count as already seen
        let mut known: HashSet<String> = likely_ports().into_iter().map(|p| p.0).collect();
        loop {
            std::thread::sleep(Duration::from_secs(2));
            let now = likely_ports();
            for (port, label) in &now {
                if !known.contains(port) {
                    let _ = app.emit("scanner-plugged", Plugged { port: port.clone(), label: label.clone() });
                }
            }
            known = now.into_iter().map(|p| p.0).collect();
        }
    });
}

fn likely_ports() -> Vec<(String, String)> {
    crate::serial::list_ports()
        .unwrap_or_default()
        .into_iter()
        .filter(|p| p.likely)
        .map(|p| (p.name, p.label))
        .collect()
}

//! Protection Scanner desktop app: the log viewer (docs/index.html) plus a native backend for
//! USB serial and a personal record in SQLite.

mod db;
mod serial;

use std::sync::Mutex;
use tauri::{Manager, State};

struct AppState {
    db: Mutex<rusqlite::Connection>,
}

fn err<E: std::fmt::Display>(e: E) -> String {
    e.to_string()
}

#[tauri::command]
fn list_ports() -> Result<Vec<serial::PortInfo>, String> {
    serial::list_ports()
}

/// Copy the log and lists from the scanner (blocking serial work runs off the UI thread)
#[tauri::command]
async fn scanner_copy(app: tauri::AppHandle, port: String) -> Result<serial::Copied, String> {
    tauri::async_runtime::spawn_blocking(move || serial::copy_all(&app, &port))
        .await
        .map_err(err)?
}

#[tauri::command]
async fn scanner_clear(port: String) -> Result<bool, String> {
    tauri::async_runtime::spawn_blocking(move || serial::clear_log(&port))
        .await
        .map_err(err)?
}

/// Add a log to the record. `lists` holds zones / ignored / flagged texts when known.
#[tauri::command]
fn import_log(
    state: State<'_, AppState>,
    text: String,
    source: String,
    offset_min: i64,
    zones: Option<String>,
    ignored: Option<String>,
    flagged: Option<String>,
) -> Result<db::ImportResult, String> {
    let mut conn = state.db.lock().map_err(err)?;
    let result = db::import(&mut conn, &text, &source, offset_min).map_err(err)?;
    for (name, text) in [("zones", zones), ("ignored", ignored), ("flagged", flagged)] {
        if let Some(t) = text {
            db::save_list(&conn, name, &t).map_err(err)?;
        }
    }
    Ok(result)
}

#[tauri::command]
fn record_summary(state: State<'_, AppState>) -> Result<db::Summary, String> {
    let conn = state.db.lock().map_err(err)?;
    db::summary(&conn).map_err(err)
}

#[tauri::command]
fn record_get(state: State<'_, AppState>, day: Option<String>) -> Result<db::Records, String> {
    let conn = state.db.lock().map_err(err)?;
    db::records(&conn, day.as_deref()).map_err(err)
}

pub fn run() {
    tauri::Builder::default()
        .setup(|app| {
            let dir = app.path().app_data_dir()?;
            std::fs::create_dir_all(&dir)?;
            let conn = db::open(&dir.join("record.sqlite"))?;
            app.manage(AppState { db: Mutex::new(conn) });
            Ok(())
        })
        .invoke_handler(tauri::generate_handler![
            list_ports,
            scanner_copy,
            scanner_clear,
            import_log,
            record_summary,
            record_get
        ])
        .run(tauri::generate_context!())
        .expect("error while running the app");
}

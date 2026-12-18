//! Protection Scanner desktop app: the log viewer (docs/index.html) plus a native backend for
//! USB serial, firmware updates, an offline map cache and a personal record in SQLite.

mod db;
pub mod flash;
mod serial;
mod tiles;
mod watch;

use std::collections::BTreeMap;
use std::path::PathBuf;
use std::sync::atomic::Ordering;
use std::sync::Mutex;
use tauri::{Manager, State};

struct AppState {
    db: Mutex<rusqlite::Connection>,
    tile_cache: PathBuf,
}

fn err<E: std::fmt::Display>(e: E) -> String {
    e.to_string()
}

// ---- Scanner over USB ----

#[tauri::command]
fn list_ports() -> Result<Vec<serial::PortInfo>, String> {
    serial::list_ports()
}

/// Copy the log and lists from the scanner (blocking serial work runs off the UI thread)
#[tauri::command]
async fn scanner_copy(app: tauri::AppHandle, port: String) -> Result<serial::Copied, String> {
    tauri::async_runtime::spawn_blocking(move || serial::copy_all(&app, &port)).await.map_err(err)?
}

#[tauri::command]
async fn scanner_clear(port: String) -> Result<bool, String> {
    tauri::async_runtime::spawn_blocking(move || serial::clear_log(&port)).await.map_err(err)?
}

#[tauri::command]
async fn scanner_lists(port: String) -> Result<serial::Copied, String> {
    tauri::async_runtime::spawn_blocking(move || serial::read_lists(&port)).await.map_err(err)?
}

#[tauri::command]
async fn scanner_version(port: String) -> Result<Option<String>, String> {
    tauri::async_runtime::spawn_blocking(move || serial::version(&port)).await.map_err(err)?
}

/// Replace list files on the scanner, then keep the same texts as the saved lists
#[tauri::command]
async fn scanner_send(
    state: State<'_, AppState>,
    port: String,
    files: BTreeMap<String, String>,
) -> Result<Option<String>, String> {
    let to_send = files.clone();
    let version = tauri::async_runtime::spawn_blocking(move || serial::send_files(&port, &to_send))
        .await
        .map_err(err)??;
    let conn = state.db.lock().map_err(err)?;
    for (path, text) in &files {
        let name = match path.as_str() {
            "/zones.txt" => "zones",
            "/whitelist.txt" => "ignored",
            _ => "flagged",
        };
        db::save_list(&conn, name, text).map_err(err)?;
    }
    Ok(version)
}

// ---- Firmware ----

#[derive(serde::Serialize, Clone)]
struct FlashProgress {
    stage: &'static str,
    done: usize,
    total: usize,
}

fn flash_with_events(app: &tauri::AppHandle, port: &str, images: Vec<Vec<u8>>) -> Result<String, String> {
    use tauri::Emitter;
    flash::flash(port, &images, &mut |stage, done, total| {
        let _ = app.emit("flash-progress", FlashProgress { stage, done, total });
    })
}

#[derive(serde::Serialize)]
struct Bundled {
    name: String,
    size: u64,
}

fn firmware_dir(app: &tauri::AppHandle) -> Result<PathBuf, String> {
    Ok(app.path().resource_dir().map_err(err)?.join("firmware"))
}

/// Firmware images shipped inside the app (merged .bin files)
#[tauri::command]
fn firmware_bundled(app: tauri::AppHandle) -> Result<Vec<Bundled>, String> {
    let mut out = Vec::new();
    if let Ok(rd) = std::fs::read_dir(firmware_dir(&app)?) {
        for e in rd.flatten() {
            let name = e.file_name().to_string_lossy().to_string();
            if name.ends_with(".bin") {
                out.push(Bundled { name, size: e.metadata().map(|m| m.len()).unwrap_or(0) });
            }
        }
    }
    out.sort_by(|a, b| b.name.cmp(&a.name));
    Ok(out)
}

/// Install the bundled firmware: every bundled image is offered and the flasher picks the one
/// for the board that is plugged in (CYD or XIAO)
#[tauri::command]
async fn flash_bundled(app: tauri::AppHandle, port: String) -> Result<String, String> {
    let mut images = Vec::new();
    for f in firmware_bundled(app.clone())? {
        images.push(std::fs::read(firmware_dir(&app)?.join(&f.name)).map_err(err)?);
    }
    if images.is_empty() {
        return Err("No firmware is bundled with this build of the app.".to_string());
    }
    tauri::async_runtime::spawn_blocking(move || flash_with_events(&app, &port, images)).await.map_err(err)?
}

/// Flash a file the user picked: raw bytes as the body, the port in the x-port header
#[tauri::command]
async fn flash_file(app: tauri::AppHandle, request: tauri::ipc::Request<'_>) -> Result<String, String> {
    let port = request
        .headers()
        .get("x-port")
        .and_then(|v| v.to_str().ok())
        .ok_or("No port given")?
        .to_string();
    let data = match request.body() {
        tauri::ipc::InvokeBody::Raw(b) => b.clone(),
        _ => return Err("Expected the firmware file's bytes".to_string()),
    };
    tauri::async_runtime::spawn_blocking(move || flash_with_events(&app, &port, vec![data])).await.map_err(err)?
}

// ---- The record ----

/// Add a log to the record. zones / ignored / flagged are saved when given.
#[tauri::command]
#[allow(clippy::too_many_arguments)]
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
fn record_get(state: State<'_, AppState>, from: Option<String>, to: Option<String>) -> Result<db::Records, String> {
    let conn = state.db.lock().map_err(err)?;
    db::records(&conn, from.as_deref(), to.as_deref()).map_err(err)
}

#[tauri::command]
fn record_lists(state: State<'_, AppState>) -> Result<db::Records, String> {
    let conn = state.db.lock().map_err(err)?;
    db::lists(&conn).map_err(err)
}

#[tauri::command]
fn device_stats(state: State<'_, AppState>) -> Result<Vec<db::DeviceStat>, String> {
    let conn = state.db.lock().map_err(err)?;
    db::device_stats(&conn).map_err(err)
}

#[tauri::command]
fn device_history(state: State<'_, AppState>, mac: String) -> Result<Vec<db::HistoryDay>, String> {
    let conn = state.db.lock().map_err(err)?;
    db::device_history(&conn, &mac.to_lowercase()).map_err(err)
}

#[tauri::command]
fn meta_all(state: State<'_, AppState>) -> Result<Vec<db::Meta>, String> {
    let conn = state.db.lock().map_err(err)?;
    db::all_meta(&conn).map_err(err)
}

#[tauri::command]
fn meta_set(state: State<'_, AppState>, mac: String, tag: String, note: String) -> Result<(), String> {
    if !db::TAGS.contains(&tag.as_str()) {
        return Err(format!("Unknown tag {tag}"));
    }
    let note: String = note.chars().take(500).collect();
    let conn = state.db.lock().map_err(err)?;
    db::set_meta(&conn, &mac, &tag, &note).map_err(err)
}

// ---- Map tiles ----

#[tauri::command]
fn tiles_offline(offline: bool) {
    tiles::OFFLINE.store(offline, Ordering::Relaxed);
}

#[tauri::command]
fn tiles_stats(state: State<'_, AppState>) -> (u64, u64) {
    tiles::stats(&state.tile_cache)
}

#[tauri::command]
fn tiles_clear(state: State<'_, AppState>) -> Result<(), String> {
    if state.tile_cache.exists() {
        std::fs::remove_dir_all(&state.tile_cache).map_err(err)?;
    }
    Ok(())
}

pub fn run() {
    tauri::Builder::default()
        .register_asynchronous_uri_scheme_protocol("tiles", |ctx, request, responder| {
            let cache = ctx.app_handle().state::<AppState>().tile_cache.clone();
            std::thread::spawn(move || responder.respond(tiles::serve(cache, request)));
        })
        .setup(|app| {
            let dir = app.path().app_data_dir()?;
            std::fs::create_dir_all(&dir)?;
            let conn = db::open(&dir.join("record.sqlite"))?;
            let tile_cache = app.path().app_cache_dir()?.join("tiles");
            app.manage(AppState { db: Mutex::new(conn), tile_cache });
            watch::start(app.handle().clone());
            Ok(())
        })
        .invoke_handler(tauri::generate_handler![
            list_ports,
            scanner_copy,
            scanner_clear,
            scanner_version,
            scanner_lists,
            scanner_send,
            firmware_bundled,
            flash_bundled,
            flash_file,
            import_log,
            record_summary,
            record_get,
            record_lists,
            device_stats,
            device_history,
            meta_all,
            meta_set,
            tiles_offline,
            tiles_stats,
            tiles_clear
        ])
        .run(tauri::generate_context!())
        .expect("error while running the app");
}

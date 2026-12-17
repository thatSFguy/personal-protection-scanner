//! The personal record: every sighting ever imported, in one SQLite file in the app-data folder.
//!
//! Each log line is stored as it was written by the scanner (JSON), plus a few columns for
//! queries. A SHA-256 of the line is unique, so importing the same log twice, or a longer copy of
//! a log imported before, only adds the new lines.

use rusqlite::{params, Connection, OptionalExtension};
use serde::Serialize;
use sha2::{Digest, Sha256};
use std::path::Path;
use std::time::{SystemTime, UNIX_EPOCH};

pub fn open(path: &Path) -> rusqlite::Result<Connection> {
    let conn = Connection::open(path)?;
    conn.execute_batch(
        "PRAGMA journal_mode = WAL;
         PRAGMA foreign_keys = ON;
         CREATE TABLE IF NOT EXISTS imports (
             id INTEGER PRIMARY KEY,
             at INTEGER NOT NULL,          -- Unix seconds
             source TEXT NOT NULL,         -- 'scanner /dev/ttyUSB0', 'file devices.jsonl'
             lines INTEGER NOT NULL,
             added INTEGER NOT NULL
         );
         CREATE TABLE IF NOT EXISTS sightings (
             id INTEGER PRIMARY KEY,       -- insertion order keeps each log's original order
             hash BLOB NOT NULL UNIQUE,
             import_id INTEGER NOT NULL REFERENCES imports(id),
             mac TEXT NOT NULL,
             utc INTEGER NOT NULL,         -- GPS time, 0 if unknown
             day TEXT NOT NULL,            -- local date YYYY-MM-DD, or '' without GPS time
             line TEXT NOT NULL            -- the log line as written by the scanner
         );
         CREATE INDEX IF NOT EXISTS sightings_day ON sightings(day);
         CREATE INDEX IF NOT EXISTS sightings_mac ON sightings(mac);
         -- Latest copy of the scanner's lists: zones, ignored, flagged
         CREATE TABLE IF NOT EXISTS lists (
             name TEXT PRIMARY KEY,
             text TEXT NOT NULL,
             updated INTEGER NOT NULL
         );",
    )?;
    Ok(conn)
}

fn now() -> i64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0)
}

/// Local date for a Unix time, given the offset the UI reports (minutes east of UTC)
fn local_day(utc: i64, offset_min: i64) -> String {
    if utc < 1_600_000_000 {
        return String::new();
    }
    // Days since 1970-01-01 to civil date (Howard Hinnant's algorithm)
    let z = (utc + offset_min * 60).div_euclid(86_400) + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z - era * 146_097;
    let yoe = (doe - doe / 1460 + doe / 36_524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = doy - (153 * mp + 2) / 5 + 1;
    let m = if mp < 10 { mp + 3 } else { mp - 9 };
    let y = yoe + era * 400 + if m <= 2 { 1 } else { 0 };
    format!("{y:04}-{m:02}-{d:02}")
}

#[derive(Serialize)]
pub struct ImportResult {
    pub lines: usize,
    pub added: usize,
    pub duplicates: usize,
    pub unreadable: usize,
}

pub fn import(conn: &mut Connection, text: &str, source: &str, offset_min: i64) -> rusqlite::Result<ImportResult> {
    let tx = conn.transaction()?;
    tx.execute(
        "INSERT INTO imports (at, source, lines, added) VALUES (?1, ?2, 0, 0)",
        params![now(), source],
    )?;
    let import_id = tx.last_insert_rowid();
    let (mut lines, mut added, mut duplicates, mut unreadable) = (0, 0, 0, 0);
    {
        let mut insert = tx.prepare(
            "INSERT OR IGNORE INTO sightings (hash, import_id, mac, utc, day, line) VALUES (?1, ?2, ?3, ?4, ?5, ?6)",
        )?;
        for raw in text.lines() {
            let line = raw.trim();
            if line.is_empty() {
                continue;
            }
            lines += 1;
            let v: serde_json::Value = match serde_json::from_str(line) {
                Ok(v) => v,
                Err(_) => {
                    unreadable += 1;
                    continue;
                }
            };
            let Some(mac) = v.get("mac").and_then(|m| m.as_str()) else {
                unreadable += 1;
                continue;
            };
            let utc = v.get("utc").and_then(|u| u.as_i64()).unwrap_or(0);
            let hash = Sha256::digest(line.as_bytes()).to_vec();
            let n = insert.execute(params![hash, import_id, mac.to_lowercase(), utc, local_day(utc, offset_min), line])?;
            if n == 1 {
                added += 1;
            } else {
                duplicates += 1;
            }
        }
    }
    tx.execute(
        "UPDATE imports SET lines = ?1, added = ?2 WHERE id = ?3",
        params![lines as i64, added as i64, import_id],
    )?;
    tx.commit()?;
    Ok(ImportResult { lines, added, duplicates, unreadable })
}

pub fn save_list(conn: &Connection, name: &str, text: &str) -> rusqlite::Result<()> {
    conn.execute(
        "INSERT INTO lists (name, text, updated) VALUES (?1, ?2, ?3)
         ON CONFLICT(name) DO UPDATE SET text = excluded.text, updated = excluded.updated",
        params![name, text, now()],
    )?;
    Ok(())
}

fn get_list(conn: &Connection, name: &str) -> rusqlite::Result<Option<String>> {
    conn.query_row("SELECT text FROM lists WHERE name = ?1", params![name], |r| r.get(0)).optional()
}

#[derive(Serialize)]
pub struct Day {
    pub day: String,
    pub sightings: i64,
    pub devices: i64,
}

#[derive(Serialize)]
pub struct Summary {
    pub sightings: i64,
    pub devices: i64,
    pub imports: i64,
    pub days: Vec<Day>,
}

pub fn summary(conn: &Connection) -> rusqlite::Result<Summary> {
    let sightings = conn.query_row("SELECT COUNT(*) FROM sightings", [], |r| r.get(0))?;
    let devices = conn.query_row("SELECT COUNT(DISTINCT mac) FROM sightings", [], |r| r.get(0))?;
    let imports = conn.query_row("SELECT COUNT(*) FROM imports", [], |r| r.get(0))?;
    let mut stmt = conn.prepare(
        "SELECT day, COUNT(*), COUNT(DISTINCT mac) FROM sightings GROUP BY day ORDER BY day DESC",
    )?;
    let days = stmt
        .query_map([], |r| Ok(Day { day: r.get(0)?, sightings: r.get(1)?, devices: r.get(2)? }))?
        .collect::<rusqlite::Result<Vec<_>>>()?;
    Ok(Summary { sightings, devices, imports, days })
}

#[derive(Serialize)]
pub struct Records {
    /// Log lines in their original order, joined with newlines (the viewer parses them)
    pub log: String,
    pub zones: Option<String>,
    pub ignored: Option<String>,
    pub flagged: Option<String>,
}

/// All sightings, or one local day ("" = sightings without GPS time)
pub fn records(conn: &Connection, day: Option<&str>) -> rusqlite::Result<Records> {
    let mut log = String::new();
    let mut push = |line: String| {
        log.push_str(&line);
        log.push('\n');
    };
    match day {
        Some(d) => {
            let mut stmt = conn.prepare("SELECT line FROM sightings WHERE day = ?1 ORDER BY id")?;
            for line in stmt.query_map(params![d], |r| r.get::<_, String>(0))? {
                push(line?);
            }
        }
        None => {
            let mut stmt = conn.prepare("SELECT line FROM sightings ORDER BY id")?;
            for line in stmt.query_map([], |r| r.get::<_, String>(0))? {
                push(line?);
            }
        }
    }
    Ok(Records {
        log,
        zones: get_list(conn, "zones")?,
        ignored: get_list(conn, "ignored")?,
        flagged: get_list(conn, "flagged")?,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn days() {
        assert_eq!(local_day(1_797_435_000, 0), "2026-12-16");
        assert_eq!(local_day(1_709_208_000, 0), "2024-02-29");
        // 2026-12-17 02:00 UTC is still the 16th in New York (UTC-5)
        assert_eq!(local_day(1_797_472_800, -300), "2026-12-16");
        assert_eq!(local_day(0, 0), "");
    }

    #[test]
    fn import_twice_adds_nothing() {
        let dir = std::env::temp_dir().join(format!("pps-test-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let mut c = open(&dir.join("t.sqlite")).unwrap();
        let log = "{\"mac\":\"AA:BB:CC:DD:EE:01\",\"utc\":1797435000}\n{\"mac\":\"aa:bb:cc:dd:ee:02\",\"utc\":0}\nnot json\n";
        let a = import(&mut c, log, "test", 0).unwrap();
        assert_eq!((a.lines, a.added, a.duplicates, a.unreadable), (3, 2, 0, 1));
        let b = import(&mut c, &format!("{log}{{\"mac\":\"aa:bb:cc:dd:ee:03\",\"utc\":0}}\n"), "test", 0).unwrap();
        assert_eq!((b.added, b.duplicates), (1, 2));
        let s = summary(&c).unwrap();
        assert_eq!((s.sightings, s.devices, s.imports), (3, 3, 2));
        assert_eq!(records(&c, Some("2026-12-16")).unwrap().log.lines().count(), 1);
        std::fs::remove_dir_all(&dir).ok();
    }
}

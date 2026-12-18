#include "storage.h"
#include "position.h"
#include "config.h"
#include "tracker.h"
#include "lists.h"
#include "zones.h"
#include "ui.h"
#include <esp_system.h>
#include <FS.h>
#ifdef STORAGE_FLASH
#include <LittleFS.h>
#else
#include <SD.h>
static const int SD_CS = 5;
#endif

static const char* LOG_PATH = "/devices.jsonl";

bool storageReady = false;
static File logFile;
static bool logFull = false;

#ifdef STORAGE_FLASH
fs::FS& files() { return LittleFS; }
const char* storageName() { return "Flash"; }
// Keep this much flash free for config, lists and safe places
static const size_t FLASH_RESERVE = 128 * 1024;
static bool flashNearlyFull() { return LittleFS.totalBytes() - LittleFS.usedBytes() < FLASH_RESERVE; }
#else
fs::FS& files() { return SD; }
const char* storageName() { return "SD card"; }
static bool flashNearlyFull() { return false; }
#endif

bool storageBegin() {
#ifdef STORAGE_FLASH
    if (!LittleFS.begin(true)) return false;  // formats the partition on first boot
#else
    if (!SD.begin(SD_CS)) return false;
#endif
    storageReady = true;
    logFull = flashNearlyFull();
    logFile = files().open(LOG_PATH, FILE_APPEND);
    return true;
}

bool storageLogFull() { return logFull; }
size_t storageLogSize() { return logFile ? logFile.size() : 0; }

bool storageLogOpen() {
    return (bool)logFile;
}

void logDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel,
               double lat, double lon, sixcell_id_t cell, const char* sigKey,
               int company, int service) {
    if (!storageReady || !logFile || logFull) return;
    // Flash fills up: check now and then (usedBytes walks the file system)
    static int sinceCheck = 0;
    if (++sinceCheck >= 200) {
        sinceCheck = 0;
        if (flashNearlyFull()) { logFull = true; Serial.println("Log full: copy it off and clear it"); return; }
    }
    char cellText[SIXCELL_TEXT_SIZE] = "";
    if (cell != 0) sixcell_to_text(cell, cellText, sizeof(cellText));
    String safeName = name;
    safeName.replace("\\", "\\\\");
    safeName.replace("\"", "\\\"");

    char buf[340];
    int n = snprintf(buf, sizeof(buf),
        "{\"mac\":\"%s\",\"name\":\"%s\",\"rssi\":%d,\"type\":\"%s\",\"channel\":%d,\"lat\":%.6f,\"lon\":%.6f,\"cell\":\"%s\",\"sig\":\"%s\",\"ts\":%lu,\"utc\":%lu}",
        mac.c_str(), safeName.c_str(), rssi,
        isBLE ? "ble" : "wifi", channel,
        lat, lon, cellText, sigKey, millis() / 1000, (unsigned long)gpsUnixTime());
    // BLE only: company ID and first service UUID, when present
    if (n > 1 && n < (int)sizeof(buf) - 40 && (company >= 0 || service >= 0)) {
        n--;  // overwrite the closing brace
        if (company >= 0) n += snprintf(buf + n, sizeof(buf) - n, ",\"co\":%d", company);
        if (service >= 0) n += snprintf(buf + n, sizeof(buf) - n, ",\"svc\":%d", service);
        snprintf(buf + n, sizeof(buf) - n, "}");
    }
    logFile.println(buf);
    logFile.flush();
}

static const char* HEALTH_PATH = "/health.txt";

static void healthLine(const char* line) {
    Serial.println(line);
    if (!storageReady) return;
    File f = files().open(HEALTH_PATH, FILE_APPEND);
    if (!f) return;
    f.println(line);
    f.close();
}

void healthBoot() {
    static const char* REASONS[] = {"unknown", "power-on", "external", "software", "panic", "int-watchdog",
                                    "task-watchdog", "watchdog", "deep-sleep", "brownout", "sdio"};
    int r = (int)esp_reset_reason();
    char line[96];
    snprintf(line, sizeof(line), "boot fw=%s reason=%s utc=%lu", FW_VERSION,
             r >= 0 && r <= 10 ? REASONS[r] : "other", (unsigned long)gpsUnixTime());
    healthLine(line);
}

void healthUpdate(int devices) {
    static unsigned long last = 0;
    if (millis() - last < 5UL * 60 * 1000) return;
    last = millis();
    char line[128];
    snprintf(line, sizeof(line), "up=%lumin heap=%u minheap=%u maxblock=%u devices=%d utc=%lu",
             millis() / 60000, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
             (unsigned)ESP.getMaxAllocHeap(), devices, (unsigned long)gpsUnixTime());
    healthLine(line);
}

static void listFiles() {
    File root = files().open("/");
    for (File f = root.openNextFile(); f; f = root.openNextFile())
        Serial.printf("FILE %s %u\n", f.name(), (unsigned)f.size());
    Serial.println("-----LS END-----");
}

static void catFile(const String& path) {
    if (logFile) logFile.flush();
    File f = files().open(path, FILE_READ);
    if (!f) { Serial.printf("-----NO FILE %s-----\n", path.c_str()); return; }
    Serial.printf("\n-----BEGIN %s %u-----\n", path.c_str(), (unsigned)f.size());
    uint8_t buf[512];
    while (int n = f.read(buf, sizeof(buf))) Serial.write(buf, n);
    f.close();
    Serial.printf("\n-----END %s-----\n", path.c_str());
}

// put <path> <size>: the app replaces one of the list files. Only these paths are accepted.
// Answers "-----PUT READY-----", then reads exactly <size> raw bytes, writes them to a temporary
// file, swaps it in and reloads the lists, and answers "-----PUT OK <path>-----" or
// "-----PUT FAIL <reason>-----".
static void putFile(const String& args) {
    int sp = args.indexOf(' ');
    String path = sp < 0 ? args : args.substring(0, sp);
    long size = sp < 0 ? -1 : args.substring(sp + 1).toInt();
    if (path != "/whitelist.txt" && path != "/flagged.txt" && path != "/zones.txt") {
        Serial.println("-----PUT FAIL path not allowed-----");
        return;
    }
    if (size < 0 || size > 32768) { Serial.println("-----PUT FAIL bad size-----"); return; }
    String tmp = path + ".new";
    File f = files().open(tmp, FILE_WRITE);
    if (!f) { Serial.println("-----PUT FAIL cannot write-----"); return; }
    Serial.println("-----PUT READY-----");
    long got = 0;
    unsigned long last = millis();
    uint8_t buf[256];
    while (got < size && millis() - last < 5000) {
        int avail = Serial.available();
        if (avail <= 0) { delay(1); continue; }
        int n = Serial.read(buf, min((long)sizeof(buf), min((long)avail, size - got)));
        if (n > 0) { f.write(buf, n); got += n; last = millis(); }
    }
    f.close();
    if (got != size) { files().remove(tmp); Serial.println("-----PUT FAIL timed out-----"); return; }
    files().remove(path);
    if (!files().rename(tmp, path)) { Serial.println("-----PUT FAIL rename-----"); return; }
    if (path == "/zones.txt") zonesBegin(); else listsReload();
    uiInvalidate();
    Serial.printf("-----PUT OK %s-----\n", path.c_str());
}

void storageSerialCommands() {
    static String line;
    while (Serial.available()) {
        char c = Serial.read();
        if (c != '\n' && c != '\r') { if (line.length() < 80) line += c; continue; }
        line.trim();
        if (line.length() && storageReady) {
            if (line == "ls") listFiles();
            else if (line.startsWith("cat ")) catFile(line.substring(4));
            else if (line.startsWith("put ")) putFile(line.substring(4));
            else if (line == "version") Serial.printf("-----VERSION %s %s-----\n", FW_VERSION, BOARD_NAME);
            else if (uiSerialCommand(line)) {}
            else if (line == "clearlog") {
                clearLog();
                clearLoggedCells();  // log each device again from now on
                Serial.println("-----CLEARED-----");
            }
        }
        line = "";
    }
}

void clearLog() {
    if (logFile) logFile.close();
    files().remove(LOG_PATH);
    logFile = files().open(LOG_PATH, FILE_APPEND);
    logFull = false;
    Serial.println("Deleted devices.jsonl");
}

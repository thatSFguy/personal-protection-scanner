#include "storage.h"
#include "position.h"
#include <FS.h>
#include <SD.h>

static const int SD_CS = 5;
static const char* LOG_PATH = "/devices.jsonl";

bool sdReady = false;
static File logFile;

bool storageBegin() {
    if (!SD.begin(SD_CS)) return false;
    sdReady = true;
    logFile = SD.open(LOG_PATH, FILE_APPEND);
    return true;
}

bool storageLogOpen() {
    return (bool)logFile;
}

void logDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel,
               double lat, double lon, sixcell_id_t cell, const char* sigKey) {
    if (!sdReady || !logFile) return;
    char cellText[SIXCELL_TEXT_SIZE] = "";
    if (cell != 0) sixcell_to_text(cell, cellText, sizeof(cellText));
    String safeName = name;
    safeName.replace("\\", "\\\\");
    safeName.replace("\"", "\\\"");

    char buf[300];
    snprintf(buf, sizeof(buf),
        "{\"mac\":\"%s\",\"name\":\"%s\",\"rssi\":%d,\"type\":\"%s\",\"channel\":%d,\"lat\":%.6f,\"lon\":%.6f,\"cell\":\"%s\",\"sig\":\"%s\",\"ts\":%lu,\"utc\":%lu}",
        mac.c_str(), safeName.c_str(), rssi,
        isBLE ? "ble" : "wifi", channel,
        lat, lon, cellText, sigKey, millis() / 1000, (unsigned long)gpsUnixTime());
    logFile.println(buf);
    logFile.flush();
}

void clearLog() {
    if (logFile) logFile.close();
    SD.remove(LOG_PATH);
    logFile = SD.open(LOG_PATH, FILE_APPEND);
    Serial.println("Deleted devices.jsonl");
}

#include "lists.h"
#include "storage.h"

std::set<String> ownDevices;
std::set<String> flaggedPrefixes;

// Stored lower case: WiFi MACs arrive upper case and BLE ones lower case
bool isWhitelisted(const String& mac) {
    String m = mac;
    m.toLowerCase();
    return ownDevices.find(m) != ownDevices.end();
}

static void createDefaultFlagged() {
    File f = files().open("/flagged.txt", FILE_WRITE);
    if (!f) return;
    f.println("# Surveillance Camera MAC Prefixes (OUI)");
    f.println("# Hikvision");
    f.println("c0:56:e3");
    f.println("44:19:b6");
    f.println("c4:2f:90");
    f.println("bc:ad:28");
    f.println("54:c4:15");
    f.println("# Dahua");
    f.println("a0:bd:1d");
    f.println("3c:ef:8c");
    f.println("40:2c:76");
    f.println("# Wyze");
    f.println("2c:aa:8e");
    f.println("7c:78:b2");
    f.println("# Ring");
    f.println("34:3e:a4");
    f.println("9c:76:13");
    f.println("# Reolink");
    f.println("ec:71:db");
    f.println("b4:6d:83");
    f.println("# Amcrest");
    f.println("9c:8e:cd");
    f.println("# TP-Link Tapo");
    f.println("60:32:b1");
    f.println("5c:a6:e6");
    f.println("# Eufy");
    f.println("8c:85:80");
    f.println("# Nest/Google");
    f.println("18:b4:30");
    f.println("64:16:66");
    // Flock Safety cameras and batteries and Raven detectors are built-in signatures
    // (signatures.cpp), with their own alert
    f.println("# Arlo");
    f.println("60:38:e0");
    f.println("# SSID/Name Patterns");
    f.println("flock");
    f.println("IPCAM");
    f.println("HiWatch");
    f.println("HIKVISION");
    f.println("Raven-");
    f.println("YICamera");
    f.println("WyzeCam");
    f.close();
    Serial.println("Created default /flagged.txt");
}

static void loadWhitelist() {
    if (!files().exists("/whitelist.txt")) return;
    File wlFile = files().open("/whitelist.txt", FILE_READ);
    if (wlFile) {
        while (wlFile.available()) {
            String line = wlFile.readStringUntil('\n');
            line.trim();
            line.toLowerCase();
            if (line.length() > 0 && !line.startsWith("#")) ownDevices.insert(line);
        }
        wlFile.close();
    }
}

static void loadFlagged() {
    if (!files().exists("/flagged.txt")) return;
    File flFile = files().open("/flagged.txt", FILE_READ);
    if (flFile) {
        while (flFile.available()) {
            String line = flFile.readStringUntil('\n');
            line.trim();
            if (line.length() == 0) continue;
            if (line.startsWith("#")) continue;
            flaggedPrefixes.insert(line);
        }
        flFile.close();
        Serial.printf("Loaded %d flagged prefixes\n", (int)flaggedPrefixes.size());
    }
}

void listsReload() {
    ownDevices.clear();
    flaggedPrefixes.clear();
    loadWhitelist();
    loadFlagged();
}

void listsBegin() {
    if (!storageReady) return;
    loadWhitelist();
    if (!files().exists("/flagged.txt")) createDefaultFlagged();
    loadFlagged();
}

void saveWhitelist() {
    if (!storageReady) return;
    File wlFile = files().open("/whitelist.txt", FILE_WRITE);
    if (wlFile) {
        for (auto& mac : ownDevices) wlFile.println(mac);
        wlFile.close();
    }
}

void saveFlagged() {
    if (!storageReady) return;
    File flFile = files().open("/flagged.txt", FILE_WRITE);
    if (flFile) {
        for (auto& p : flaggedPrefixes) flFile.println(p);
        flFile.close();
    }
}

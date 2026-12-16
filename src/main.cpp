// Personal Protection Scanner v0.3
// Scans WiFi (promiscuous mode) and BLE devices, logs JSON with GPS/grid location,
// detects following via grid-based tracking, alerts for flagged devices.
#include <WiFi.h>
#include "esp_wifi.h"
#include "esp_wifi_types.h"
#include <NimBLEDevice.h>
#include <TFT_eSPI.h>
#include <TinyGPS++.h>
#include <SPI.h>
#include <FS.h>
#include <SD.h>
#include <GARSplus.h>
#include <vector>
#include <set>
#include <map>
#include <algorithm>
#include <cmath>

#define FW_VERSION "v0.5"

// Pins
// ESP32 RX (receives FROM GPS TX) = GPIO27
// ESP32 TX (sends TO GPS RX) = GPIO22
const int GPS_RX = 22;
const int GPS_TX = 27;
const int SD_CS = 5;
const int TFT_BACKLIGHT = 21;

// Touch calibration data for CYD in portrait mode (rotation 0)
uint16_t touchCalData[5] = {339, 3470, 237, 3438, 2};

// Objects
TFT_eSPI tft = TFT_eSPI();
HardwareSerial gpsSerial(2);
TinyGPSPlus gps;
NimBLEScan* pBLEScan;

uint16_t touchX, touchY;

// --- Configuration (saved to /config.txt on SD) ---
struct Config {
    int gridSize;        // GARSplus resolution in meters (2-1000)
    int followGrids;     // Number of distinct grids to trigger following alert
    int maxDevices;      // Max tracked devices in memory
    int channelHopMs;    // Channel hop interval in ms
    int bleScanInterval; // Seconds between BLE scans
};
Config cfg = { 50, 3, 150, 500, 5 };

// UI States
enum State { SCAN, WHITELIST, FLAG, CONFIG };
State currentState = SCAN;

// Portrait layout: 240 x 320
struct Button {
    int x, y, w, h;
    const char* label;
};
Button navBtns[4] = {
    {0,   280, 60, 40, "WhtLst"},
    {60,  280, 60, 40, "Flag"},
    {120, 280, 60, 40, "Scan"},
    {180, 280, 60, 40, "Cfg"}
};
Button scrollUp   = {200, 30, 40, 40, "UP"};
Button scrollDown = {200, 230, 40, 40, "DN"};

// Data structures
struct DeviceInfo {
    String mac;
    String name;
    int rssi;
    int channel;       // WiFi channel, 0 for BLE
    bool isBLE;
    unsigned long lastSeen;
};

// Grid-based tracking: MAC -> { gridID: bestRSSI }
struct GridTrack {
    std::map<String, int> grids;  // gridID -> best RSSI
};

std::map<String, DeviceInfo> latestDevices;
std::map<String, GridTrack> gridTracking;
std::set<String> ownDevices;
std::set<String> flaggedPrefixes;

// Current grid ID for our position
char currentGrid[GARSPLUS_ID_SIZE] = "";

// Track what's been logged to avoid duplicates: MAC -> last logged grid (or "!" for no-GPS first-seen)
std::map<String, String> loggedGrids;

// Alert state
bool alertFlagged = false;
bool alertFollowing = false;
String alertMac;
String alertName;
String alertReason;
int alertSpots = 0;
bool alertIsBLE = false;
bool alertActive = false;  // persistent alert screen showing

// Monitored devices: MAC -> grid count when user hit "Monitor" (re-alert after 5 more grids)
std::map<String, int> monitoredDevices;
bool alertScreenDrawn = false;  // avoid redrawing every loop

// File for logging
File logFile;
bool sdReady = false;

// Scroll & redraw
int scrollOffset = 0;
bool needsRedraw = true;
bool needsFullClear = true;
int flagScrollOffset = 0;

// Scan state machine (BLE only - WiFi is continuous via promiscuous mode)
enum ScanPhase { IDLE, BLE_SCANNING, BLE_DONE };
ScanPhase scanPhase = IDLE;
unsigned long lastScanStart = 0;
bool bleScanComplete = false;

// --- Promiscuous mode ---
#define MAX_CHANNEL 13
uint8_t currentChannel = 1;
unsigned long lastChannelHop = 0;

// Ring buffer for sniffed WiFi devices (single producer / single consumer)
struct SniffedDevice {
    char mac[18];
    char name[33];
    int rssi;
    uint8_t channel;
};
#define SNIFF_BUF_SIZE 32
volatile SniffedDevice sniffBuffer[SNIFF_BUF_SIZE];
volatile int sniffWriteIdx = 0;
volatile int sniffReadIdx = 0;

// Forward declarations
void logDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel, double lat, double lon, const char* grid);
void handleTouch(uint16_t x, uint16_t y);
void drawScan();
void doWhitelist();
void doFlag();
void doConfig();
void handleWhitelistTouch(uint16_t x, uint16_t y);
void handleFlagTouch(uint16_t x, uint16_t y);
void handleConfigTouch(uint16_t x, uint16_t y);
void drawNavButtons();
void drawScrollButtons();
void loadWhitelist();
void saveWhitelist();
void loadFlagged();
void saveFlagged();
void loadConfig();
void saveConfig();
void checkAlert(const String& mac, const String& name, bool isBLE);
void checkFollowing(const String& mac, const String& name, bool isBLE);
bool inRect(uint16_t tx, uint16_t ty, Button& b);
void processBleResults(double lat, double lon);
void createDefaultFlagged();
String toLowerStr(const String& s);
void processDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel, double lat, double lon);
void evictOldest();

// Hex lookup for MAC formatting (no snprintf in callback)
static const char HEX_CHARS[] = "0123456789ABCDEF";

static void byteToHex(uint8_t b, char* out) {
    out[0] = HEX_CHARS[b >> 4];
    out[1] = HEX_CHARS[b & 0x0F];
}

static void formatMac(const uint8_t* addr, char* out) {
    for (int i = 0; i < 6; i++) {
        byteToHex(addr[i], &out[i * 3]);
        if (i < 5) out[i * 3 + 2] = ':';
    }
    out[17] = '\0';
}

// --- WiFi sniffer callback (runs on core 0 WiFi task) ---
void wifiSnifferCallback(void* buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT) return;

    const wifi_promiscuous_pkt_t* pkt = (wifi_promiscuous_pkt_t*)buf;
    const uint8_t* payload = pkt->payload;
    int len = pkt->rx_ctrl.sig_len;
    if (len < 24) return;

    uint8_t subtype = (payload[0] >> 4) & 0x0F;
    if (subtype != 8 && subtype != 5) return; // beacons + probe responses only

    char mac[18];
    formatMac(&payload[10], mac);

    char ssid[33] = {0};
    int tagOffset = 36;
    if (tagOffset < len) {
        if (payload[tagOffset] == 0 && tagOffset + 1 < len) {
            uint8_t ssidLen = payload[tagOffset + 1];
            if (ssidLen > 0 && ssidLen <= 32 && tagOffset + 2 + (int)ssidLen <= len) {
                memcpy(ssid, &payload[tagOffset + 2], ssidLen);
                ssid[ssidLen] = '\0';
            }
        }
    }

    int nextWrite = (sniffWriteIdx + 1) % SNIFF_BUF_SIZE;
    if (nextWrite != sniffReadIdx) {
        SniffedDevice* slot = (SniffedDevice*)&sniffBuffer[sniffWriteIdx];
        memcpy(slot->mac, mac, 18);
        memcpy(slot->name, ssid, 33);
        slot->rssi = pkt->rx_ctrl.rssi;
        slot->channel = pkt->rx_ctrl.channel;
        sniffWriteIdx = nextWrite;
    }
}

void bleScanCB(NimBLEScanResults results) {
    bleScanComplete = true;
}

bool inRect(uint16_t tx, uint16_t ty, Button& b) {
    return tx >= b.x && tx <= b.x + b.w && ty >= b.y && ty <= b.y + b.h;
}

String toLowerStr(const String& s) {
    String result = s;
    result.toLowerCase();
    return result;
}

void createDefaultFlagged() {
    File f = SD.open("/flagged.txt", FILE_WRITE);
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
    f.println("# Flock Safety");
    f.println("58:8e:81");
    f.println("ec:1b:bd");
    f.println("90:35:ea");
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

// --- Config persistence ---
void loadConfig() {
    if (!SD.exists("/config.txt")) return;
    File f = SD.open("/config.txt", FILE_READ);
    if (!f) return;
    while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        int eq = line.indexOf('=');
        if (eq < 0) continue;
        String key = line.substring(0, eq);
        int val = line.substring(eq + 1).toInt();
        if (key == "gridSize") cfg.gridSize = constrain(val, 2, 1000);
        else if (key == "followGrids") cfg.followGrids = constrain(val, 2, 20);
        else if (key == "maxDevices") cfg.maxDevices = constrain(val, 50, 500);
        else if (key == "channelHopMs") cfg.channelHopMs = constrain(val, 100, 5000);
        else if (key == "bleScanInterval") cfg.bleScanInterval = constrain(val, 2, 30);
    }
    f.close();
    Serial.printf("Config loaded: grid=%dm follow=%d maxDev=%d chHop=%dms ble=%ds\n",
                  cfg.gridSize, cfg.followGrids, cfg.maxDevices, cfg.channelHopMs, cfg.bleScanInterval);
}

void saveConfig() {
    if (!sdReady) return;
    File f = SD.open("/config.txt", FILE_WRITE);
    if (!f) return;
    f.printf("gridSize=%d\n", cfg.gridSize);
    f.printf("followGrids=%d\n", cfg.followGrids);
    f.printf("maxDevices=%d\n", cfg.maxDevices);
    f.printf("channelHopMs=%d\n", cfg.channelHopMs);
    f.printf("bleScanInterval=%d\n", cfg.bleScanInterval);
    f.close();
}

void setup() {
    Serial.begin(115200);
    Serial.printf("Protection Scanner %s starting...\n", FW_VERSION);
    gpsSerial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);

    pinMode(TFT_BACKLIGHT, OUTPUT);
    digitalWrite(TFT_BACKLIGHT, HIGH);

    tft.init();
    tft.setRotation(0);
    tft.fillScreen(TFT_BLACK);
    tft.setTouch(touchCalData);

    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(2);
    tft.println("Protection Scanner");
    tft.setTextSize(1);
    tft.println(FW_VERSION);
    tft.setTextSize(2);
    tft.println("Initializing...");

    // Initialize SD card
    if (!SD.begin(SD_CS)) {
        tft.println("SD Card failed!");
    } else {
        sdReady = true;
        tft.println("SD Card OK");
        logFile = SD.open("/devices.jsonl", FILE_APPEND);
        if (!logFile) {
            tft.println("Log file failed!");
        } else {
            tft.println("Log file OK");
        }
    }

    // Initialize WiFi + promiscuous mode
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();

    esp_wifi_set_promiscuous_rx_cb(wifiSnifferCallback);
    wifi_promiscuous_filter_t filter = { .filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT };
    esp_wifi_set_promiscuous_filter(&filter);
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);
    Serial.println("Promiscuous mode enabled (mgmt only)");

    // Initialize BLE
    NimBLEDevice::init("");
    pBLEScan = NimBLEDevice::getScan();
    pBLEScan->setActiveScan(true);
    pBLEScan->setInterval(100);
    pBLEScan->setWindow(99);

    // Load config and lists from SD
    if (sdReady) {
        loadConfig();
        loadWhitelist();
        if (!SD.exists("/flagged.txt")) {
            createDefaultFlagged();
        }
        loadFlagged();
    }

    Serial.printf("Free heap: %d\n", ESP.getFreeHeap());
    tft.println("Ready");
    delay(1000);
    tft.fillScreen(TFT_BLACK);
    needsFullClear = true;
    needsRedraw = true;
}

void loop() {
    // Parse GPS + debug (dump raw NMEA to serial)
    static unsigned long lastGpsDebug = 0;
    static int gpsCharsTotal = 0;
    static char nmeaBuf[120];
    static int nmeaPos = 0;
    while (gpsSerial.available() > 0) {
        char c = gpsSerial.read();
        gps.encode(c);
        gpsCharsTotal++;
        // Capture raw NMEA lines for debug
        if (c == '$') nmeaPos = 0;
        if (nmeaPos < (int)sizeof(nmeaBuf) - 1) nmeaBuf[nmeaPos++] = c;
        if (c == '\n') {
            nmeaBuf[nmeaPos] = '\0';
            if (nmeaPos > 5) Serial.printf("NMEA: %s", nmeaBuf);
            nmeaPos = 0;
        }
    }
    if (millis() - lastGpsDebug > 10000) {
        lastGpsDebug = millis();
        Serial.printf("GPS: chars=%d sats=%d valid=%d lat=%.6f lon=%.6f\n",
                      gpsCharsTotal, gps.satellites.value(),
                      gps.location.isValid() ? 1 : 0,
                      gps.location.lat(), gps.location.lng());
    }
    double lat = gps.location.isValid() ? gps.location.lat() : 0.0;
    double lon = gps.location.isValid() ? gps.location.lng() : 0.0;

    // Update our grid position
    if (gps.location.isValid()) {
        garsplus_encode(lat, lon, cfg.gridSize, currentGrid, sizeof(currentGrid));
    } else {
        currentGrid[0] = '\0';
    }

    // Handle touch
    if (tft.getTouch(&touchX, &touchY)) {
        handleTouch(touchX, touchY);
        delay(300);
    }

    // Channel hopping
    if (millis() - lastChannelHop >= (unsigned long)cfg.channelHopMs) {
        lastChannelHop = millis();
        currentChannel++;
        if (currentChannel > MAX_CHANNEL) currentChannel = 1;
        esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);
    }

    // Process sniffed WiFi devices from ring buffer
    int processed = 0;
    while (sniffReadIdx != sniffWriteIdx && processed < 8) {
        volatile SniffedDevice* slot = &sniffBuffer[sniffReadIdx];
        String mac = String((const char*)slot->mac);
        String name = String((const char*)slot->name);
        int rssi = slot->rssi;
        uint8_t channel = slot->channel;
        sniffReadIdx = (sniffReadIdx + 1) % SNIFF_BUF_SIZE;
        processed++;

        if (ownDevices.find(mac) != ownDevices.end()) continue;
        processDevice(mac, name, rssi, false, channel, lat, lon);
    }

    // BLE scan state machine
    switch (scanPhase) {
        case IDLE:
            if (millis() - lastScanStart > (unsigned long)(cfg.bleScanInterval * 1000)) {
                esp_wifi_set_promiscuous(false);
                bleScanComplete = false;
                pBLEScan->start(2, bleScanCB, false);
                scanPhase = BLE_SCANNING;
                lastScanStart = millis();
            }
            break;
        case BLE_SCANNING:
            if (bleScanComplete) scanPhase = BLE_DONE;
            break;
        case BLE_DONE:
            processBleResults(lat, lon);
            pBLEScan->clearResults();
            esp_wifi_set_promiscuous(true);
            needsRedraw = true;
            scanPhase = IDLE;
            break;
    }

    // Handle alerts - enter persistent alert screen
    if ((alertFlagged || alertFollowing) && !alertActive) {
        alertActive = true;
        alertScreenDrawn = false;
    }

    if (alertActive) {
        if (!alertScreenDrawn) {
            alertScreenDrawn = true;
            bool isFlagged = alertFlagged;
            alertFlagged = false;
            alertFollowing = false;

            uint16_t bgColor = isFlagged ? TFT_RED : TFT_ORANGE;
            uint16_t textColor = isFlagged ? TFT_WHITE : TFT_BLACK;
            tft.fillScreen(bgColor);

            tft.setCursor(10, 20);
            tft.setTextSize(3);
            tft.setTextColor(textColor);
            tft.println(isFlagged ? "FLAGGED!" : "FOLLOWING?");

            tft.setTextSize(2);
            tft.setCursor(10, 60);
            tft.printf("[%s]\n", alertIsBLE ? "BLE" : "WiFi");

            tft.setTextSize(1);
            tft.setCursor(10, 90);
            tft.printf("MAC: %s\n", alertMac.c_str());
            tft.printf("Name: %s\n", alertName.c_str());
            if (isFlagged) {
                tft.printf("Match: %s\n", alertReason.c_str());
            } else {
                tft.printf("Seen in %d grids\n", alertSpots);
            }

            // Draw Monitor button (left half)
            tft.fillRect(10, 200, 100, 50, TFT_BLUE);
            tft.drawRect(10, 200, 100, 50, TFT_WHITE);
            tft.setTextSize(2);
            tft.setTextColor(TFT_WHITE);
            tft.setCursor(20, 215);
            tft.print("Monitor");

            // Draw Whitelist button (right half)
            tft.fillRect(130, 200, 100, 50, TFT_GREEN);
            tft.drawRect(130, 200, 100, 50, TFT_BLACK);
            tft.setTextSize(2);
            tft.setTextColor(TFT_BLACK);
            tft.setCursor(132, 215);
            tft.print("Ignore");
        }
        // Don't draw normal UI while alert is active
        // Touch is handled in handleTouch via alertActive check
    } else {
        // Draw UI
        switch (currentState) {
            case SCAN:      drawScan(); break;
            case WHITELIST:  doWhitelist(); break;
            case FLAG:       doFlag(); break;
            case CONFIG:     doConfig(); break;
        }
    }

    delay(20);
}

// --- Central device processing ---
void evictOldest() {
    String oldestMac;
    unsigned long oldestTime = ULONG_MAX;
    for (auto& p : latestDevices) {
        if (p.second.lastSeen < oldestTime) {
            oldestTime = p.second.lastSeen;
            oldestMac = p.first;
        }
    }
    if (oldestMac.length() > 0) {
        latestDevices.erase(oldestMac);
        gridTracking.erase(oldestMac);
        loggedGrids.erase(oldestMac);
    }
}

void processDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel, double lat, double lon) {
    // Evict if at capacity and this is a new MAC
    if (latestDevices.find(mac) == latestDevices.end() &&
        (int)latestDevices.size() >= cfg.maxDevices) {
        evictOldest();
    }

    // Update latest info
    latestDevices[mac] = {mac, name.length() > 0 ? name : mac, rssi, channel, isBLE, millis()};

    // Grid-based tracking
    char grid[GARSPLUS_ID_SIZE] = "";
    if (gps.location.isValid()) {
        garsplus_encode(lat, lon, cfg.gridSize, grid, sizeof(grid));
    }

    if (grid[0] != '\0') {
        String gridStr(grid);
        auto& track = gridTracking[mac];
        auto it = track.grids.find(gridStr);
        if (it == track.grids.end()) {
            track.grids[gridStr] = rssi;
        } else if (rssi > it->second) {
            it->second = rssi; // keep strongest
        }
        // Cap grid entries per device to prevent unbounded growth
        if ((int)track.grids.size() > cfg.followGrids * 3) {
            track.grids.erase(track.grids.begin());
        }
    }

    // Only log when device enters a new grid cell (or first seen with no GPS)
    String gridKey = (grid[0] != '\0') ? String(grid) : String("!");
    auto logIt = loggedGrids.find(mac);
    if (logIt == loggedGrids.end() || logIt->second != gridKey) {
        loggedGrids[mac] = gridKey;
        logDevice(mac, name, rssi, isBLE, channel, lat, lon, grid);
    }

    checkAlert(mac, name, isBLE);
    if (grid[0] != '\0') {
        checkFollowing(mac, name, isBLE);
    }

    needsRedraw = true;
}

void processBleResults(double lat, double lon) {
    NimBLEScanResults results = pBLEScan->getResults();
    int count = results.getCount();
    for (int i = 0; i < count; ++i) {
        NimBLEAdvertisedDevice dev = results.getDevice(i);
        String mac = String(dev.getAddress().toString().c_str());
        String name = String(dev.getName().c_str());
        int rssi = dev.getRSSI();
        if (ownDevices.find(mac) != ownDevices.end()) continue;
        processDevice(mac, name, rssi, true, 0, lat, lon);
    }
}

void logDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel, double lat, double lon, const char* grid) {
    if (!sdReady || !logFile) return;
    String safeName = name;
    safeName.replace("\\", "\\\\");
    safeName.replace("\"", "\\\"");

    char buf[300];
    snprintf(buf, sizeof(buf),
        "{\"mac\":\"%s\",\"name\":\"%s\",\"rssi\":%d,\"type\":\"%s\",\"channel\":%d,\"lat\":%.6f,\"lon\":%.6f,\"grid\":\"%s\",\"ts\":%lu}",
        mac.c_str(), safeName.c_str(), rssi,
        isBLE ? "ble" : "wifi", channel,
        lat, lon, grid, millis() / 1000);
    logFile.println(buf);
    logFile.flush();
}

void checkAlert(const String& mac, const String& name, bool isBLE) {
    if (alertActive) return;  // don't queue new alerts while one is showing
    // If monitored, only re-alert for flagged if seen in 5+ more grids
    auto monIt = monitoredDevices.find(mac);
    if (monIt != monitoredDevices.end()) {
        auto gridIt = gridTracking.find(mac);
        int currentGrids = (gridIt != gridTracking.end()) ? (int)gridIt->second.grids.size() : 0;
        if (currentGrids < monIt->second + 5) return;  // not enough new grids yet
    }
    String lowMac = toLowerStr(mac);
    String lowName = toLowerStr(name);
    for (auto& prefix : flaggedPrefixes) {
        String lowPrefix = toLowerStr(prefix);
        if (lowName.startsWith(lowPrefix) || lowMac.startsWith(lowPrefix)) {
            alertFlagged = true;
            alertMac = mac;
            alertName = name;
            alertReason = prefix;
            alertIsBLE = isBLE;
            return;
        }
    }
}

void checkFollowing(const String& mac, const String& name, bool isBLE) {
    if (alertActive) return;
    // If monitored, only re-alert if seen in 5+ more grids since monitoring
    auto monIt = monitoredDevices.find(mac);
    int threshold = cfg.followGrids;
    if (monIt != monitoredDevices.end()) {
        threshold = monIt->second + 5;
    }
    auto it = gridTracking.find(mac);
    if (it == gridTracking.end()) return;
    int numGrids = (int)it->second.grids.size();
    if (numGrids >= threshold) {
        alertFollowing = true;
        alertMac = mac;
        alertName = name;
        alertSpots = numGrids;
        alertIsBLE = isBLE;
    }
}

// --- Touch handling ---
void handleTouch(uint16_t x, uint16_t y) {
    // Handle alert screen buttons first
    if (alertActive) {
        // Monitor button: 10,200 100x50
        if (x >= 10 && x <= 110 && y >= 200 && y <= 250) {
            // Record current grid count — will re-alert after 5 more grids
            auto gridIt = gridTracking.find(alertMac);
            int currentGrids = (gridIt != gridTracking.end()) ? (int)gridIt->second.grids.size() : 0;
            monitoredDevices[alertMac] = currentGrids;
            alertActive = false;
            alertScreenDrawn = false;
            needsFullClear = true;
            needsRedraw = true;
            Serial.printf("Monitoring %s (grids=%d, re-alert at %d)\n", alertMac.c_str(), currentGrids, currentGrids + 5);
            return;
        }
        // Whitelist/Ignore button: 130,200 100x50
        if (x >= 130 && x <= 230 && y >= 200 && y <= 250) {
            ownDevices.insert(alertMac);
            latestDevices.erase(alertMac);
            gridTracking.erase(alertMac);
            loggedGrids.erase(alertMac);
            monitoredDevices.erase(alertMac);
            saveWhitelist();
            alertActive = false;
            alertScreenDrawn = false;
            needsFullClear = true;
            needsRedraw = true;
            Serial.printf("Whitelisted %s\n", alertMac.c_str());
            return;
        }
        return;  // ignore other touches while alert is showing
    }
    for (int i = 0; i < 4; ++i) {
        if (inRect(x, y, navBtns[i])) {
            State newState = (State)i;
            // Map: 0=WHITELIST, 1=FLAG, 2=SCAN, 3=CONFIG
            if (i == 0) newState = WHITELIST;
            else if (i == 1) newState = FLAG;
            else if (i == 2) newState = SCAN;
            else newState = CONFIG;
            if (newState != currentState) {
                currentState = newState;
                scrollOffset = 0;
                flagScrollOffset = 0;
                needsFullClear = true;
                needsRedraw = true;
            }
            return;
        }
    }
    if (currentState == SCAN) {
        if (inRect(x, y, scrollUp)) { if (scrollOffset > 0) { scrollOffset--; needsRedraw = true; } return; }
        if (inRect(x, y, scrollDown)) { scrollOffset++; needsRedraw = true; return; }
    }
    if (currentState == FLAG) {
        if (inRect(x, y, scrollUp)) { if (flagScrollOffset > 0) { flagScrollOffset--; needsRedraw = true; } return; }
        if (inRect(x, y, scrollDown)) { flagScrollOffset++; needsRedraw = true; return; }
    }
    if (currentState == WHITELIST) handleWhitelistTouch(x, y);
    else if (currentState == FLAG) handleFlagTouch(x, y);
    else if (currentState == CONFIG) handleConfigTouch(x, y);
}

// --- Drawing ---
void drawNavButtons() {
    for (int i = 0; i < 4; ++i) {
        Button& btn = navBtns[i];
        State btnState = (i == 0) ? WHITELIST : (i == 1) ? FLAG : (i == 2) ? SCAN : CONFIG;
        bool active = (currentState == btnState);
        uint16_t bg = active ? TFT_DARKGREY : TFT_BLACK;
        uint16_t fg = active ? TFT_GREEN : TFT_WHITE;
        tft.fillRect(btn.x, btn.y, btn.w, btn.h, bg);
        tft.drawRect(btn.x, btn.y, btn.w, btn.h, fg);
        tft.setTextColor(fg);
        tft.setTextSize(1);
        int textW = strlen(btn.label) * 6;
        tft.setCursor(btn.x + (btn.w - textW) / 2, btn.y + 16);
        tft.print(btn.label);
    }
}

void drawScrollButtons() {
    tft.fillRect(scrollUp.x, scrollUp.y, scrollUp.w, scrollUp.h, TFT_DARKGREY);
    tft.drawRect(scrollUp.x, scrollUp.y, scrollUp.w, scrollUp.h, TFT_WHITE);
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(2);
    tft.setCursor(scrollUp.x + 8, scrollUp.y + 10);
    tft.print("^");

    tft.fillRect(scrollDown.x, scrollDown.y, scrollDown.w, scrollDown.h, TFT_DARKGREY);
    tft.drawRect(scrollDown.x, scrollDown.y, scrollDown.w, scrollDown.h, TFT_WHITE);
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(2);
    tft.setCursor(scrollDown.x + 8, scrollDown.y + 10);
    tft.print("v");
}

void drawScan() {
    if (!needsRedraw) return;
    needsRedraw = false;

    if (needsFullClear) {
        needsFullClear = false;
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, 5);
        tft.print("Scanner");
        tft.setTextSize(1);
        tft.setCursor(160, 10);
        tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
        tft.print(FW_VERSION);
        drawNavButtons();
        drawScrollButtons();
    }

    // Sort by RSSI using pointers
    std::vector<DeviceInfo*> sorted;
    sorted.reserve(latestDevices.size());
    for (auto& pair : latestDevices) {
        sorted.push_back(&pair.second);
    }
    std::sort(sorted.begin(), sorted.end(), [](const DeviceInfo* a, const DeviceInfo* b) {
        return a->rssi > b->rssi;
    });

    int maxItems = 17;
    int maxScroll = (int)sorted.size() - maxItems;
    if (maxScroll < 0) maxScroll = 0;
    if (scrollOffset > maxScroll) scrollOffset = maxScroll;

    int cy = 30;
    tft.setTextSize(1);

    // Status line
    char phaseStr[16] = "";
    if (scanPhase == BLE_SCANNING) snprintf(phaseStr, sizeof(phaseStr), "[BLE]");
    else snprintf(phaseStr, sizeof(phaseStr), "[Ch%2d]", currentChannel);

    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.printf("GPS:%-5s Tot:%-3d%s", gps.location.isValid() ? "OK" : "NoFix", (int)latestDevices.size(), phaseStr);
    int px = tft.getCursorX();
    if (px < 196) tft.fillRect(px, cy, 196 - px, 8, TFT_BLACK);
    cy += 10;

    // Grid + coords line
    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.setCursor(0, cy);
    if (currentGrid[0]) {
        // Show abbreviated grid (last 8 chars are most distinctive)
        int glen = strlen(currentGrid);
        const char* gshow = glen > 12 ? currentGrid + glen - 12 : currentGrid;
        tft.printf("G:%s        ", gshow);
    } else {
        double lat = gps.location.isValid() ? gps.location.lat() : 0.0;
        double lon = gps.location.isValid() ? gps.location.lng() : 0.0;
        tft.printf("%.4f,%.4f          ", lat, lon);
    }
    cy += 12;

    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.print("T Name             Ch RSSI");
    cy += 9;
    tft.drawLine(0, cy, 196, cy, TFT_DARKGREY);
    cy += 3;

    for (int i = scrollOffset; i < (int)sorted.size() && i < scrollOffset + maxItems; ++i) {
        DeviceInfo* dev = sorted[i];
        uint16_t color;
        if (dev->rssi > -50) color = TFT_GREEN;
        else if (dev->rssi > -70) color = TFT_YELLOW;
        else if (dev->rssi > -85) color = TFT_ORANGE;
        else color = TFT_RED;
        tft.setTextColor(color, TFT_BLACK);

        char typeChar = dev->isBLE ? 'B' : 'W';
        String dn = dev->name;
        if (dn.length() > 16) dn = dn.substring(0, 16);
        char chBuf[4] = "  ";
        if (!dev->isBLE) snprintf(chBuf, sizeof(chBuf), "%2d", dev->channel);

        tft.setCursor(0, cy);
        tft.printf("%c %-16s %s %4d", typeChar, dn.c_str(), chBuf, dev->rssi);
        cy += 13;
    }
    if (cy < 268) tft.fillRect(0, cy, 196, 268 - cy, TFT_BLACK);

    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.setCursor(0, 270);
    if ((int)sorted.size() > maxItems) {
        tft.printf("%d-%d of %d   ", scrollOffset + 1,
                   min(scrollOffset + maxItems, (int)sorted.size()),
                   (int)sorted.size());
    } else {
        tft.printf("%d devices   ", (int)sorted.size());
    }
}

void doWhitelist() {
    if (!needsRedraw) return;
    needsRedraw = false;

    if (needsFullClear) {
        needsFullClear = false;
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, 5);
        tft.print("Whitelist");
        drawNavButtons();
    }

    int cy = 30;
    tft.setTextSize(1);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.println("Touch device to toggle          ");
    cy += 10;
    tft.drawLine(0, cy, 240, cy, TFT_DARKGREY);
    cy += 4;

    for (auto& pair : latestDevices) {
        if (cy > 268) break;
        String mac = pair.first;
        bool isOwn = ownDevices.find(mac) != ownDevices.end();
        tft.setTextColor(isOwn ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
        tft.setCursor(0, cy);
        String dn = pair.second.name;
        if (dn.length() > 22) dn = dn.substring(0, 22);
        tft.printf("%s %-22s   ", isOwn ? "[X]" : "[ ]", dn.c_str());
        cy += 14;
    }
    if (cy < 268) tft.fillRect(0, cy, 240, 268 - cy, TFT_BLACK);
}

void doFlag() {
    if (!needsRedraw) return;
    needsRedraw = false;

    if (needsFullClear) {
        needsFullClear = false;
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, 5);
        tft.print("Flagged");
        drawNavButtons();
        drawScrollButtons();
    }

    std::vector<String> prefixes(flaggedPrefixes.begin(), flaggedPrefixes.end());

    int cy = 30;
    tft.setTextSize(1);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.printf("%d prefixes loaded           ", (int)prefixes.size());
    cy += 10;
    tft.drawLine(0, cy, 196, cy, TFT_DARKGREY);
    cy += 4;

    int maxItems = 22;
    int maxScroll = (int)prefixes.size() - maxItems;
    if (maxScroll < 0) maxScroll = 0;
    if (flagScrollOffset > maxScroll) flagScrollOffset = maxScroll;

    for (int i = flagScrollOffset; i < (int)prefixes.size() && i < flagScrollOffset + maxItems; ++i) {
        if (cy > 260) break;
        bool isMacPrefix = (prefixes[i].indexOf(':') >= 0);
        tft.setTextColor(isMacPrefix ? TFT_RED : TFT_YELLOW, TFT_BLACK);
        tft.setCursor(0, cy);
        String display = prefixes[i];
        if (display.length() > 30) display = display.substring(0, 30);
        tft.printf("%-32s", display.c_str());
        cy += 10;
    }
    if (cy < 268) tft.fillRect(0, cy, 196, 268 - cy, TFT_BLACK);

    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.setCursor(0, 270);
    if ((int)prefixes.size() > maxItems) {
        tft.printf("%d-%d of %d   ", flagScrollOffset + 1,
                   min(flagScrollOffset + maxItems, (int)prefixes.size()),
                   (int)prefixes.size());
    } else {
        tft.printf("%d entries   ", (int)prefixes.size());
    }
}

// --- Config screen ---
// Config items with labels, current values, min, max, step
struct ConfigItem {
    const char* label;
    int* value;
    int min;
    int max;
    int step;
    const char* unit;
};

void doConfig() {
    if (!needsRedraw) return;
    needsRedraw = false;

    if (needsFullClear) {
        needsFullClear = false;
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, 5);
        tft.print("Config");
        tft.setTextSize(1);
        tft.setCursor(160, 10);
        tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
        tft.print(FW_VERSION);
        drawNavButtons();
    }

    ConfigItem items[] = {
        {"Grid Size",     &cfg.gridSize,        2, 1000, 10, "m"},
        {"Follow Grids",  &cfg.followGrids,      2,   20,  1, ""},
        {"Max Devices",   &cfg.maxDevices,       50,  500, 50, ""},
        {"Ch Hop",        &cfg.channelHopMs,    100, 5000, 100, "ms"},
        {"BLE Interval",  &cfg.bleScanInterval,   2,   30,  1, "s"},
    };
    int numItems = 5;

    int cy = 35;
    int rowH = 40;

    tft.setTextSize(1);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.print("          -   value   +");
    cy += 12;

    for (int i = 0; i < numItems; i++) {
        // Label
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(1);
        tft.setCursor(0, cy + 4);
        tft.printf("%-14s", items[i].label);

        // [-] button at x=90
        tft.fillRect(90, cy, 30, 24, TFT_DARKGREY);
        tft.drawRect(90, cy, 30, 24, TFT_WHITE);
        tft.setTextColor(TFT_WHITE);
        tft.setTextSize(2);
        tft.setCursor(100, cy + 4);
        tft.print("-");

        // Value
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setTextSize(2);
        char valBuf[16];
        snprintf(valBuf, sizeof(valBuf), "%d%s", *items[i].value, items[i].unit);
        // Center value in 60px space starting at x=125
        int valW = strlen(valBuf) * 12;
        int valX = 125 + (60 - valW) / 2;
        if (valX < 125) valX = 125;
        tft.setCursor(valX, cy + 4);
        // Clear value area first
        tft.fillRect(125, cy, 60, 24, TFT_BLACK);
        tft.setCursor(valX, cy + 4);
        tft.print(valBuf);

        // [+] button at x=190
        tft.fillRect(190, cy, 30, 24, TFT_DARKGREY);
        tft.drawRect(190, cy, 30, 24, TFT_WHITE);
        tft.setTextColor(TFT_WHITE);
        tft.setTextSize(2);
        tft.setCursor(198, cy + 4);
        tft.print("+");

        cy += rowH;
    }

    // Delete log button
    cy += 4;
    tft.fillRect(0, cy, 140, 22, TFT_MAROON);
    tft.drawRect(0, cy, 140, 22, TFT_RED);
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(1);
    tft.setCursor(8, cy + 7);
    tft.print("Delete devices.jsonl");

    // Free heap display
    cy += 28;
    tft.setTextSize(1);
    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.printf("Heap: %dK  Dev: %d/%d     ", ESP.getFreeHeap() / 1024, (int)latestDevices.size(), cfg.maxDevices);
}

void handleConfigTouch(uint16_t x, uint16_t y) {
    ConfigItem items[] = {
        {"Grid Size",     &cfg.gridSize,        2, 1000, 10, "m"},
        {"Follow Grids",  &cfg.followGrids,      2,   20,  1, ""},
        {"Max Devices",   &cfg.maxDevices,       50,  500, 50, ""},
        {"Ch Hop",        &cfg.channelHopMs,    100, 5000, 100, "ms"},
        {"BLE Interval",  &cfg.bleScanInterval,   2,   30,  1, "s"},
    };
    int numItems = 5;
    int startY = 47;
    int rowH = 40;

    for (int i = 0; i < numItems; i++) {
        int rowY = startY + i * rowH;
        if (y >= rowY && y < rowY + 24) {
            if (x >= 90 && x < 120) {
                *items[i].value -= items[i].step;
                if (*items[i].value < items[i].min) *items[i].value = items[i].min;
                saveConfig();
                needsRedraw = true;
                return;
            }
            if (x >= 190 && x < 220) {
                *items[i].value += items[i].step;
                if (*items[i].value > items[i].max) *items[i].value = items[i].max;
                saveConfig();
                needsRedraw = true;
                return;
            }
        }
    }

    // Delete log button area: starts at startY + numItems*rowH + 4, height 22
    int delBtnY = startY + numItems * rowH + 4;
    if (y >= delBtnY && y < delBtnY + 22 && x >= 0 && x < 140) {
        if (logFile) logFile.close();
        SD.remove("/devices.jsonl");
        logFile = SD.open("/devices.jsonl", FILE_APPEND);
        loggedGrids.clear();
        Serial.println("Deleted devices.jsonl");
        // Flash confirmation
        tft.fillRect(0, delBtnY, 200, 22, TFT_GREEN);
        tft.setTextColor(TFT_BLACK);
        tft.setTextSize(1);
        tft.setCursor(8, delBtnY + 7);
        tft.print("Deleted!");
        delay(800);
        needsFullClear = true;
        needsRedraw = true;
    }
}

void handleWhitelistTouch(uint16_t x, uint16_t y) {
    int listY = y - 30 - 14;
    if (listY < 0) return;
    int index = listY / 14;
    int i = 0;
    for (auto& pair : latestDevices) {
        if (i == index) {
            String mac = pair.first;
            if (ownDevices.find(mac) != ownDevices.end()) ownDevices.erase(mac);
            else ownDevices.insert(mac);
            saveWhitelist();
            needsRedraw = true;
            return;
        }
        i++;
        if (i > 16) break;
    }
}

void handleFlagTouch(uint16_t x, uint16_t y) {
    int listY = y - 44;
    if (listY < 0) return;
    int index = listY / 10 + flagScrollOffset;
    std::vector<String> prefixes(flaggedPrefixes.begin(), flaggedPrefixes.end());
    if (index >= 0 && index < (int)prefixes.size()) {
        flaggedPrefixes.erase(prefixes[index]);
        saveFlagged();
        needsRedraw = true;
    }
}

void loadWhitelist() {
    if (!SD.exists("/whitelist.txt")) return;
    File wlFile = SD.open("/whitelist.txt", FILE_READ);
    if (wlFile) {
        while (wlFile.available()) {
            String line = wlFile.readStringUntil('\n');
            line.trim();
            if (line.length() > 0) ownDevices.insert(line);
        }
        wlFile.close();
    }
}

void saveWhitelist() {
    if (!sdReady) return;
    File wlFile = SD.open("/whitelist.txt", FILE_WRITE);
    if (wlFile) {
        for (auto& mac : ownDevices) wlFile.println(mac);
        wlFile.close();
    }
}

void loadFlagged() {
    if (!SD.exists("/flagged.txt")) return;
    File flFile = SD.open("/flagged.txt", FILE_READ);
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

void saveFlagged() {
    if (!sdReady) return;
    File flFile = SD.open("/flagged.txt", FILE_WRITE);
    if (flFile) {
        for (auto& p : flaggedPrefixes) flFile.println(p);
        flFile.close();
    }
}

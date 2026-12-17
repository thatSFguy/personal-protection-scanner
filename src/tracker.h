#pragma once
#include <Arduino.h>
#include <SixCell.h>
#include <map>
#include <vector>

struct DeviceInfo {
    String mac;
    String name;
    int rssi;
    int channel;               // WiFi channel, 0 for BLE
    bool isBLE;
    int sig;                   // signatures.h id, or SIG_NONE
    unsigned long firstSeen;   // first sighting since it entered the device table
    unsigned long runStart;    // start of the current stretch of being nearby
    unsigned long lastSeen;
    // Places this device was seen in (see activePlace() in position.h)
    std::vector<uint16_t> placeIds;     // recent places, oldest first (capped)
    int places;                         // distinct places counted (not capped)
    uint8_t score;                      // threat score 0-100
    // Bounding box of where it was seen while counting places (fixed devices stay small)
    float minLat, maxLat, minLon, maxLon;
    bool hasBox;

    unsigned long dwellSec() const { return (lastSeen - runStart) / 1000; }
    unsigned long knownMin() const { return (lastSeen - firstSeen) / 60000; }
    float spreadM() const;  // diagonal of the bounding box, meters (0 = one spot)
};

// A gap longer than this ends a stretch of being nearby (dwell starts over)
const unsigned long DWELL_GAP_MS = 3UL * 60 * 1000;

// Score at or above which a device is shown as "watching" (amber)
const uint8_t SCORE_WATCH = 40;

extern std::map<String, DeviceInfo> latestDevices;

// Record one sighting: update the device, count places, score, log, check alerts
// company / service: BLE company ID and first 16-bit service UUID, -1 if none (logged only)
void processDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel, int sig,
                   int company = -1, int service = -1);

int placeCount(const String& mac);

// Drop everything known about a device (after whitelisting)
void forgetDevice(const String& mac);

// Forget which cell each device was last logged in (after the log is cleared)
void clearLoggedCells();

// Forget all counted places
void resetPlaces();

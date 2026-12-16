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
    unsigned long runStart;    // start of the current stretch of being nearby
    unsigned long lastSeen;
    // Place tracking: a new place counts only when the device is seen in a cell that
    // is not the same as, or next to, a place already counted for it, so position
    // jitter across a cell edge doesn't count as movement.
    std::vector<sixcell_id_t> anchors;  // counted places, oldest first (capped)
    int places;                         // total places counted (not capped)
    uint8_t score;                      // threat score 0-100

    unsigned long dwellSec() const { return (lastSeen - runStart) / 1000; }
};

// A gap longer than this ends a stretch of being nearby (dwell starts over)
const unsigned long DWELL_GAP_MS = 3UL * 60 * 1000;

// Score at or above which a device is shown as "watching" (amber)
const uint8_t SCORE_WATCH = 40;

extern std::map<String, DeviceInfo> latestDevices;

// Record one sighting: update the device, count places, score, log, check alerts
void processDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel, int sig);

int placeCount(const String& mac);

// Drop everything known about a device (after whitelisting)
void forgetDevice(const String& mac);

// Forget which cell each device was last logged in (after the log is cleared)
void clearLoggedCells();

// Forget all counted places (after the cell level changes: cells of different levels never match)
void resetPlaces();

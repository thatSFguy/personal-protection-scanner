#pragma once
#include <Arduino.h>
#include <SixCell.h>
#include <map>
#include <vector>

struct DeviceInfo {
    String mac;
    String name;
    int rssi;
    int channel;       // WiFi channel, 0 for BLE
    bool isBLE;
    unsigned long lastSeen;
};

// Place tracking: a new place counts only when a device is seen in a cell that is
// not the same as, or next to, any place already counted for it, so position
// jitter across a cell edge doesn't count as movement.
struct PlaceTrack {
    std::vector<sixcell_id_t> anchors;  // counted places, oldest first (capped)
    int places = 0;                     // total places counted (not capped)
};

extern std::map<String, DeviceInfo> latestDevices;

// Record one sighting: update the device table, count places, log, check alerts
void processDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel);

int placeCount(const String& mac);

// Drop everything known about a device (after whitelisting)
void forgetDevice(const String& mac);

// Forget which cell each device was last logged in (after the log is cleared)
void clearLoggedCells();

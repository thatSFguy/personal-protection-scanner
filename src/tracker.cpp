#include "tracker.h"
#include "alerts.h"
#include "config.h"
#include "position.h"
#include "storage.h"
#include "ui.h"
#include <climits>

std::map<String, DeviceInfo> latestDevices;
static std::map<String, PlaceTrack> placeTracking;

// Track what's been logged to avoid duplicates: MAC -> last logged cell (0 = first seen without GPS)
static std::map<String, sixcell_id_t> loggedCells;

static void evictOldest() {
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
        placeTracking.erase(oldestMac);
        loggedCells.erase(oldestMac);
    }
}

int placeCount(const String& mac) {
    auto it = placeTracking.find(mac);
    return it != placeTracking.end() ? it->second.places : 0;
}

void forgetDevice(const String& mac) {
    latestDevices.erase(mac);
    placeTracking.erase(mac);
    loggedCells.erase(mac);
}

void clearLoggedCells() {
    loggedCells.clear();
}

void processDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel) {
    // Evict if at capacity and this is a new MAC
    if (latestDevices.find(mac) == latestDevices.end() &&
        (int)latestDevices.size() >= cfg.maxDevices) {
        evictOldest();
    }

    // Update latest info
    latestDevices[mac] = {mac, name.length() > 0 ? name : mac, rssi, channel, isBLE, millis()};

    // Place tracking
    sixcell_id_t cell = currentCell;
    if (cell != 0) {
        auto& track = placeTracking[mac];
        sixcell_id_t near[9];
        int nearCount = 0;
        sixcell_neighbors(cell, 1, near, 9, &nearCount);
        bool known = false;
        for (sixcell_id_t a : track.anchors) {
            for (int i = 0; i < nearCount && !known; i++) known = (near[i] == a);
            if (known) break;
        }
        if (!known) {
            track.anchors.push_back(cell);
            track.places++;
            // Cap stored anchors per device; the place count keeps growing
            if ((int)track.anchors.size() > cfg.followGrids * 3) {
                track.anchors.erase(track.anchors.begin());
            }
        }
    }

    // Only log when device enters a new cell (or first seen with no GPS)
    auto logIt = loggedCells.find(mac);
    if (logIt == loggedCells.end() || logIt->second != cell) {
        loggedCells[mac] = cell;
        logDevice(mac, name, rssi, isBLE, channel, curLat(), curLon(), cell);
    }

    checkAlert(mac, name, isBLE);
    if (cell != 0) {
        checkFollowing(mac, name, isBLE);
    }

    uiRequestRedraw();
}

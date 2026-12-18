#include "tracker.h"
#include "alerts.h"
#include "config.h"
#include "position.h"
#include "signatures.h"
#include "storage.h"
#include "ui.h"
#include "zones.h"
#include <climits>

std::map<String, DeviceInfo> latestDevices;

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
        loggedCells.erase(oldestMac);
    }
}

int placeCount(const String& mac) {
    auto it = latestDevices.find(mac);
    return it != latestDevices.end() ? it->second.places : 0;
}

void forgetDevice(const String& mac) {
    latestDevices.erase(mac);
    loggedCells.erase(mac);
}

void clearLoggedCells() {
    loggedCells.clear();
}

void resetPlaces() {
    for (auto& p : latestDevices) {
        p.second.placeIds.clear();
        p.second.places = 0;
        p.second.hasBox = false;
        p.second.score = 0;
    }
    loggedCells.clear();
}

float DeviceInfo::spreadM() const {
    return hasBox ? (float)distanceM(minLat, minLon, maxLat, maxLon) : 0.0f;
}

// Threat score 0-100: places seen (up to 50), time nearby (up to 25), signature (up to 25).
// The places part scales with how far apart they are: a roadside router seen from several
// spots on one street stays low, a device seen across town gets the full 50.
static uint8_t computeScore(const DeviceInfo& d) {
    float places = min(d.places, cfg.followGrids) / (float)cfg.followGrids;
    places *= min(1.0f, d.spreadM() / (float)cfg.followSpreadM);
    float dwellMin = d.dwellSec() / 60.0f;
    float dwell = min(dwellMin, (float)cfg.dwellAlertMin) / cfg.dwellAlertMin;
    int sigPts = 0;
    // Surveillance equipment is reported on its own, not as a threat that follows you
    const Signature* s = signatureById(d.sig);
    if (s && !s->surveillance) {
        sigPts = s->conf == Confidence::High ? 25 : s->conf == Confidence::Medium ? 15 : 5;
    }
    int score = (int)(places * 50 + dwell * 25 + 0.5f) + sigPts;
    return (uint8_t)min(score, 100);
}

static void countPlace(DeviceInfo& d, uint16_t place) {
    float lat = curLat(), lon = curLon();
    if (!d.hasBox) {
        d.minLat = d.maxLat = lat;
        d.minLon = d.maxLon = lon;
        d.hasBox = true;
    } else {
        d.minLat = min(d.minLat, lat); d.maxLat = max(d.maxLat, lat);
        d.minLon = min(d.minLon, lon); d.maxLon = max(d.maxLon, lon);
    }
    for (uint16_t p : d.placeIds) if (p == place) return;
    d.placeIds.push_back(place);
    d.places++;
    // Cap stored places per device; the place count keeps growing
    if ((int)d.placeIds.size() > cfg.followGrids * 3) d.placeIds.erase(d.placeIds.begin());
}

void processDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel, int sig,
                   int company, int service) {
    unsigned long now = millis();
    auto it = latestDevices.find(mac);
    if (it == latestDevices.end()) {
        if ((int)latestDevices.size() >= cfg.maxDevices) evictOldest();
        DeviceInfo fresh;
        fresh.mac = mac;
        fresh.name = mac;
        fresh.rssi = rssi;
        fresh.channel = channel;
        fresh.isBLE = isBLE;
        fresh.sig = SIG_NONE;
        fresh.firstSeen = now;
        fresh.runStart = now;
        fresh.hasBox = false;
        fresh.minLat = fresh.maxLat = fresh.minLon = fresh.maxLon = 0;
        fresh.lastSeen = now;
        fresh.places = 0;
        fresh.score = 0;
        it = latestDevices.emplace(mac, fresh).first;
    }
    DeviceInfo& d = it->second;

    if (now - d.lastSeen > DWELL_GAP_MS) d.runStart = now;  // was gone: start a new stretch
    d.lastSeen = now;
    if (name.length() > 0) d.name = name;
    d.rssi = rssi;
    d.channel = channel;
    if (sig != SIG_NONE && d.sig != sig) {
        d.sig = sig;
        Serial.printf("Signature %s: %s rssi=%d\n", signatureById(sig)->key, mac.c_str(), rssi);
    }

    sixcell_id_t cell = currentCell;
    if (uint16_t place = activePlace()) countPlace(d, place);
    d.score = computeScore(d);

    // Only log when device enters a new cell (or first seen with no GPS)
    auto logIt = loggedCells.find(mac);
    if (logIt == loggedCells.end() || logIt->second != cell) {
        loggedCells[mac] = cell;
        const Signature* s = signatureById(d.sig);
        logDevice(mac, name, rssi, isBLE, channel, curLat(), curLon(), cell, s ? s->key : "", company, service);
    }

    checkAlerts(d);
    uiRequestRedraw();
}

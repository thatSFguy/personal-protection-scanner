#include "alerts.h"
#include "config.h"
#include "lists.h"
#include "tracker.h"
#include <map>

bool alertFlagged = false;
bool alertFollowing = false;
bool alertActive = false;
String alertMac;
String alertName;
String alertReason;
int alertSpots = 0;
bool alertIsBLE = false;

// Monitored devices: MAC -> place count when user hit "Monitor" (re-alert after 5 more places)
static std::map<String, int> monitoredDevices;

static String toLowerStr(const String& s) {
    String result = s;
    result.toLowerCase();
    return result;
}

void checkAlert(const String& mac, const String& name, bool isBLE) {
    if (alertActive) return;  // don't queue new alerts while one is showing
    // If monitored, only re-alert for flagged if seen in 5+ more places
    auto monIt = monitoredDevices.find(mac);
    if (monIt != monitoredDevices.end()) {
        if (placeCount(mac) < monIt->second + 5) return;  // not enough new places yet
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
    // If monitored, only re-alert if seen in 5+ more places since monitoring
    auto monIt = monitoredDevices.find(mac);
    int threshold = cfg.followGrids;
    if (monIt != monitoredDevices.end()) {
        threshold = monIt->second + 5;
    }
    int numPlaces = placeCount(mac);
    if (numPlaces >= threshold) {
        alertFollowing = true;
        alertMac = mac;
        alertName = name;
        alertSpots = numPlaces;
        alertIsBLE = isBLE;
    }
}

void alertMonitorCurrent() {
    int currentPlaces = placeCount(alertMac);
    monitoredDevices[alertMac] = currentPlaces;
    alertActive = false;
    Serial.printf("Monitoring %s (places=%d, re-alert at %d)\n", alertMac.c_str(), currentPlaces, currentPlaces + 5);
}

void alertWhitelistCurrent() {
    ownDevices.insert(alertMac);
    forgetDevice(alertMac);
    monitoredDevices.erase(alertMac);
    saveWhitelist();
    alertActive = false;
    Serial.printf("Whitelisted %s\n", alertMac.c_str());
}

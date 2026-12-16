#include "alerts.h"
#include "config.h"
#include "lists.h"
#include "signatures.h"
#include "tracker.h"
#include <map>

AlertKind pendingAlert = AlertKind::None;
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

static void raise(AlertKind kind, const DeviceInfo& d, const String& reason) {
    pendingAlert = kind;
    alertMac = d.mac;
    alertName = d.name;
    alertReason = reason;
    alertSpots = d.places;
    alertIsBLE = d.isBLE;
}

static bool flagMatch(const DeviceInfo& d, String& matched) {
    String lowMac = toLowerStr(d.mac);
    String lowName = toLowerStr(d.name);
    for (auto& prefix : flaggedPrefixes) {
        String lowPrefix = toLowerStr(prefix);
        if (lowName.startsWith(lowPrefix) || lowMac.startsWith(lowPrefix)) {
            matched = prefix;
            return true;
        }
    }
    return false;
}

void checkAlerts(const DeviceInfo& d) {
    if (alertActive || pendingAlert != AlertKind::None) return;  // one alert at a time

    // Monitored devices alert again only after 5 more places
    auto monIt = monitoredDevices.find(d.mac);
    bool monitored = monIt != monitoredDevices.end();
    if (monitored && d.places < monIt->second + 5) return;

    String matched;
    if (flagMatch(d, matched)) {
        raise(AlertKind::Flagged, d, matched);
        return;
    }

    if (d.places >= cfg.followGrids) {
        raise(AlertKind::Following, d, String("Seen in ") + d.places + " places");
        return;
    }

    const Signature* s = signatureById(d.sig);
    // Trackers: a High or Medium match alerts after staying near you, any match after 2 places
    if (s && s->tracker && !monitored) {
        unsigned long dwellMin = d.dwellSec() / 60;
        bool strong = s->conf >= Confidence::Medium;
        if ((strong && dwellMin >= (unsigned long)cfg.dwellAlertMin) || d.places >= 2) {
            raise(AlertKind::Tracker, d, String(s->label) + ", near you " + dwellMin + " min");
        }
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

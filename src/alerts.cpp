#include "alerts.h"
#include "buzzer.h"
#include "config.h"
#include "lists.h"
#include "position.h"
#include "signatures.h"
#include "tracker.h"
#include <map>
#include <set>
#include <vector>

static const size_t MAX_QUEUED = 6;
static std::vector<AlertInfo> queue;

// MAC -> place count the device must reach before it may alert again
static std::map<String, int> snoozedUntil;
static std::set<String> watched;
// Surveillance devices already reported since power-up
static std::set<String> surveillanceSeen;

static String toLowerStr(const String& s) {
    String result = s;
    result.toLowerCase();
    return result;
}

static bool queued(const String& mac) {
    for (auto& a : queue) if (a.mac == mac) return true;
    return false;
}

static void raise(AlertKind kind, const DeviceInfo& d, const String& reason) {
    if (queue.size() >= MAX_QUEUED) return;
    queue.push_back({kind, d.mac, d.name, reason, d.isBLE, d.score});
    Serial.printf("Alert %d: %s %s\n", (int)kind, d.mac.c_str(), reason.c_str());
    buzzerAlert(kind);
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

bool isFlaggedDevice(const DeviceInfo& d) {
    String matched;
    return flagMatch(d, matched);
}

void checkAlerts(const DeviceInfo& d) {
    if (queued(d.mac)) return;

    // Surveillance equipment is fixed: report it once per power-up (in safe places too), and
    // never as following or flagged (the default flag list also matches "flock" names)
    const Signature* sig = signatureById(d.sig);
    if (sig && sig->surveillance) {
        if (cfg.surveillanceAlerts && surveillanceSeen.insert(d.mac).second) {
            raise(AlertKind::Surveillance, d, String(sig->label) + ", " + d.rssi + " dBm");
        }
        return;
    }

    // Snoozed devices alert again only after enough new places
    auto sn = snoozedUntil.find(d.mac);
    bool snoozed = sn != snoozedUntil.end();
    if (snoozed && d.places < sn->second) return;

    String matched;
    if (flagMatch(d, matched)) {
        raise(AlertKind::Flagged, d, String("Flag list match: ") + matched);
        return;
    }

    // In a safe place only the flag list alerts
    if (currentZone >= 0) return;

    // Following: enough places, spread far enough apart that a fixed device can't explain it,
    // and around for long enough that a car beside you in traffic doesn't count
    bool spreadOk = d.spreadM() >= cfg.followSpreadM;
    if (d.places >= cfg.followGrids && spreadOk && d.knownMin() >= (unsigned long)cfg.dwellAlertMin) {
        raise(AlertKind::Following, d, String("Seen in ") + d.places + " places, " +
              String(d.spreadM() / 1000.0f, 1) + " km apart, " + d.knownMin() + " min");
        return;
    }

    // Trackers: a High or Medium match alerts after staying near you, any match after 2 places
    const Signature* s = sig;
    if (s && s->tracker && !snoozed) {
        unsigned long dwellMin = d.dwellSec() / 60;
        bool strong = s->conf >= Confidence::Medium;
        if ((strong && dwellMin >= (unsigned long)cfg.dwellAlertMin) || (d.places >= 2 && spreadOk)) {
            raise(AlertKind::Tracker, d, String(s->label) + ", near you " + dwellMin + " min");
        }
    }
}

const AlertInfo* currentAlert() {
    return queue.empty() ? nullptr : &queue.front();
}

int alertsWaiting() {
    return queue.empty() ? 0 : (int)queue.size() - 1;
}

static void snooze(const String& mac, int morePlaces) {
    snoozedUntil[mac] = placeCount(mac) + morePlaces;
}

void alertDismiss() {
    if (queue.empty()) return;
    snooze(queue.front().mac, cfg.followGrids);
    queue.erase(queue.begin());
}

void alertWatch() {
    if (queue.empty()) return;
    setWatched(queue.front().mac, true);
    queue.erase(queue.begin());
}

void alertWhitelist() {
    if (queue.empty()) return;
    whitelistDevice(queue.front().mac);
}

bool isWatched(const String& mac) {
    return watched.count(mac) > 0;
}

void setWatched(const String& mac, bool on) {
    if (on) {
        watched.insert(mac);
        snooze(mac, 5);
        Serial.printf("Watching %s\n", mac.c_str());
    } else {
        watched.erase(mac);
    }
}

void whitelistDevice(const String& mac) {
    String m = mac;
    m.toLowerCase();
    ownDevices.insert(m);
    saveWhitelist();
    forgetDevice(mac);
    watched.erase(mac);
    snoozedUntil.erase(mac);
    for (size_t i = 0; i < queue.size();) {
        if (queue[i].mac == mac) queue.erase(queue.begin() + i); else i++;
    }
    Serial.printf("Whitelisted %s\n", mac.c_str());
}

void flagDevice(const String& mac) {
    flaggedPrefixes.insert(mac);
    saveFlagged();
    snoozedUntil.erase(mac);
    Serial.printf("Flagged %s\n", mac.c_str());
}

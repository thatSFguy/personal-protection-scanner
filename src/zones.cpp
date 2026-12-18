#include "zones.h"
#include "position.h"
#include "storage.h"
#include <cmath>
#include <map>
#include <algorithm>

std::vector<Zone> zones;

const char* const ZONE_NAMES[] = {"Home", "Work", "School", "Family", "Friend", "Gym", "Other"};
const int ZONE_NAME_COUNT = sizeof(ZONE_NAMES) / sizeof(ZONE_NAMES[0]);
const int ZONE_RADII[] = {100, 150, 250, 400, 600, 1000};
const int ZONE_RADIUS_COUNT = sizeof(ZONE_RADII) / sizeof(ZONE_RADII[0]);

static const char* ZONES_PATH = "/zones.txt";
static const int FINGERPRINT_SIZE = 8;
static const unsigned long AP_RECENT_MS = 120000;
static const size_t AP_TABLE_MAX = 64;

struct ApSeen { int rssi; unsigned long lastSeen; };
static std::map<String, ApSeen> recentAps;

// Locally administered (randomized) MACs move with phones: never use them as landmarks
static bool fixedMac(const String& mac) {
    if (mac.length() < 2) return false;
    char c = toupper(mac[1]);
    return !(c == '2' || c == '6' || c == 'A' || c == 'E');
}

void noteAccessPoint(const String& bssid, int rssi) {
    if (!fixedMac(bssid)) return;
    auto it = recentAps.find(bssid);
    if (it == recentAps.end() && recentAps.size() >= AP_TABLE_MAX) {
        auto oldest = recentAps.begin();
        for (auto i = recentAps.begin(); i != recentAps.end(); ++i)
            if (i->second.lastSeen < oldest->second.lastSeen) oldest = i;
        recentAps.erase(oldest);
    }
    recentAps[bssid] = {rssi, millis()};
}

static bool heardRecently(const String& bssid) {
    auto it = recentAps.find(bssid);
    return it != recentAps.end() && millis() - it->second.lastSeen < AP_RECENT_MS;
}

static bool fingerprintMatch(const Zone& z) {
    int n = z.bssids.size();
    if (n == 0) return false;
    int need = max(1, min(3, (n + 1) / 2));
    int seen = 0;
    for (auto& b : z.bssids) if (heardRecently(b) && ++seen >= need) return true;
    return false;
}

double distanceM(double lat1, double lon1, double lat2, double lon2) {
    const double R = 6371000.0, D2R = M_PI / 180.0;
    double x = (lon2 - lon1) * D2R * cos((lat1 + lat2) / 2 * D2R);
    double y = (lat2 - lat1) * D2R;
    return sqrt(x * x + y * y) * R;
}

void zonesBegin() {
    zones.clear();
    currentZone = -1;   // checked again within 2 s
    if (!storageReady || !files().exists(ZONES_PATH)) return;
    File f = files().open(ZONES_PATH, FILE_READ);
    if (!f) return;
    // One zone per line: name,lat,lon,radiusM[,bssid;bssid;...]
    while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        if (!line.length() || line.startsWith("#")) continue;
        int a = line.indexOf(','), b = line.indexOf(',', a + 1), c = line.indexOf(',', b + 1);
        if (a < 0 || b < 0 || c < 0) continue;
        int d = line.indexOf(',', c + 1);
        Zone z;
        z.name = line.substring(0, a);
        z.lat = line.substring(a + 1, b).toDouble();
        z.lon = line.substring(b + 1, c).toDouble();
        z.radiusM = line.substring(c + 1, d < 0 ? line.length() : d).toInt();
        if (d >= 0) {
            String list = line.substring(d + 1);
            int start = 0;
            while (start < (int)list.length()) {
                int semi = list.indexOf(';', start);
                if (semi < 0) semi = list.length();
                String bssid = list.substring(start, semi);
                bssid.trim();
                if (bssid.length()) z.bssids.push_back(bssid);
                start = semi + 1;
            }
        }
        if (z.radiusM > 0) zones.push_back(z);
    }
    f.close();
    Serial.printf("Loaded %d safe places\n", (int)zones.size());
}

void saveZones() {
    if (!storageReady) return;
    File f = files().open(ZONES_PATH, FILE_WRITE);
    if (!f) return;
    f.println("# name,lat,lon,radiusM,bssid;bssid;...  (lat,lon 0,0 = WiFi only)");
    for (auto& z : zones) {
        f.printf("%s,%.6f,%.6f,%d,", z.name.c_str(), z.lat, z.lon, z.radiusM);
        for (size_t i = 0; i < z.bssids.size(); i++) f.printf("%s%s", i ? ";" : "", z.bssids[i].c_str());
        f.println();
    }
    f.close();
}

int zoneNow() {
    for (size_t i = 0; i < zones.size(); i++) {
        const Zone& z = zones[i];
        bool hasPoint = z.lat != 0 || z.lon != 0;
        if (hasPoint && hasFix() && distanceM(curLat(), curLon(), z.lat, z.lon) <= z.radiusM) return (int)i;
        if (fingerprintMatch(z)) return (int)i;
    }
    return -1;
}

bool addZoneHere() {
    // Fingerprint: strongest fixed access points heard in the last minute
    std::vector<std::pair<int, String>> aps;
    for (auto& p : recentAps) {
        if (millis() - p.second.lastSeen < 60000) aps.push_back({p.second.rssi, p.first});
    }
    std::sort(aps.begin(), aps.end(), [](const std::pair<int, String>& a, const std::pair<int, String>& b) { return a.first > b.first; });
    if (!hasFix() && aps.empty()) return false;

    // First unused preset name
    const char* name = ZONE_NAMES[ZONE_NAME_COUNT - 1];
    for (int n = 0; n < ZONE_NAME_COUNT; n++) {
        bool used = false;
        for (auto& z : zones) used |= z.name == ZONE_NAMES[n];
        if (!used) { name = ZONE_NAMES[n]; break; }
    }
    // 250 m by default: indoor GPS can wander a few hundred meters
    Zone z;
    z.name = name;
    z.lat = hasFix() ? curLat() : 0;
    z.lon = hasFix() ? curLon() : 0;
    z.radiusM = 250;
    for (size_t i = 0; i < aps.size() && (int)i < FINGERPRINT_SIZE; i++) z.bssids.push_back(aps[i].second);
    zones.push_back(z);
    saveZones();
    Serial.printf("Saved safe place %s at %.6f,%.6f with %d access points\n", name, z.lat, z.lon, (int)z.bssids.size());
    return true;
}

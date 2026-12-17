#pragma once
// Safe places (home, work, ...): circles where following and tracker alerts pause.
#include <Arduino.h>
#include <vector>

struct Zone {
    String name;
    double lat, lon;            // 0,0 = saved without a GPS fix (WiFi only)
    int radiusM;
    std::vector<String> bssids; // WiFi fingerprint: fixed access points seen when saved
};

extern std::vector<Zone> zones;

extern const char* const ZONE_NAMES[];   // preset names (no keyboard on the device)
extern const int ZONE_NAME_COUNT;
extern const int ZONE_RADII[];           // radius choices in meters
extern const int ZONE_RADIUS_COUNT;

void zonesBegin();   // load /zones.txt (again: replaces the zones in memory)
void saveZones();

// Index of the zone we are in, or -1: inside its GPS circle (when there is a fix),
// or hearing enough of its access points in the last 2 minutes
int zoneNow();

// Save the current location (GPS and/or WiFi fingerprint) as a new zone;
// false with neither a fix nor any access points heard
bool addZoneHere();

// Scanner hook: a WiFi access point beacon was heard (before whitelist filtering)
void noteAccessPoint(const String& bssid, int rssi);

// Distance in meters between two positions (equirectangular; fine at city scale)
double distanceM(double lat1, double lon1, double lat2, double lon2);

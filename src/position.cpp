#include "position.h"
#include "config.h"
#include "zones.h"

// GPS pins, set with build flags in platformio.ini. Defaults match the Marauder wiring:
// GPS TX -> ESP32 IO22 (RGB LED pad), GPS RX <- ESP32 IO27 (SPI header CS).
// A fresh build can use the IO35 header instead: -D GPS_RX_PIN=35 -D GPS_TX_PIN=-1
// (IO35 is input-only, which is fine: the firmware never sends to the GPS).
#ifndef GPS_RX_PIN
#define GPS_RX_PIN 22
#endif
#ifndef GPS_TX_PIN
#define GPS_TX_PIN 27
#endif
static const int GPS_RX = GPS_RX_PIN;
static const int GPS_TX = GPS_TX_PIN;

static HardwareSerial gpsSerial(2);
TinyGPSPlus gps;

sixcell_id_t currentCell = 0;
int currentZone = -1;
static uint16_t placeId = 0;      // current place (0 = none yet)
static bool placeActive = false;
static double placeLat = 0, placeLon = 0;
static uint16_t nextPlaceId = 1;

// Places are geographic: coming back within placeSpacingM of an earlier place reuses its ID,
// so driving the same road out and back does not double the places a roadside device is seen in.
struct PlaceAnchor { uint16_t id; float lat, lon; };
static const int MAX_ANCHORS = 128;  // oldest is replaced when full
static PlaceAnchor anchors[MAX_ANCHORS];
static int anchorCount = 0, anchorNext = 0;

static void enterPlace(double lat, double lon) {
    int best = -1;
    double bestD = cfg.placeSpacingM;
    for (int i = 0; i < anchorCount; i++) {
        double dd = distanceM(lat, lon, anchors[i].lat, anchors[i].lon);
        if (dd < bestD) { bestD = dd; best = i; }
    }
    if (best >= 0) {
        placeId = anchors[best].id;
        placeLat = anchors[best].lat;
        placeLon = anchors[best].lon;
        Serial.printf("Back at place %u (%.0f m away)\n", placeId, bestD);
        return;
    }
    placeId = nextPlaceId;
    nextPlaceId = nextPlaceId == 0xFFFF ? 1 : nextPlaceId + 1;
    placeLat = lat;
    placeLon = lon;
    anchors[anchorNext] = {placeId, (float)lat, (float)lon};
    anchorNext = (anchorNext + 1) % MAX_ANCHORS;
    if (anchorCount < MAX_ANCHORS) anchorCount++;
    Serial.printf("Place %u at %.6f,%.6f (%d sats)\n", placeId, lat, lon, (int)gps.satellites.value());
}
char currentCellText[SIXCELL_TEXT_SIZE] = "";

void positionBegin() {
    gpsSerial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
}

bool hasFix() { return gps.location.isValid() && gps.location.age() < 5000; }
bool goodFix() { return hasFix() && gps.satellites.isValid() && gps.satellites.value() >= 6; }
uint16_t activePlace() { return placeActive ? placeId : 0; }
double curLat() { return hasFix() ? gps.location.lat() : 0.0; }
double curLon() { return hasFix() ? gps.location.lng() : 0.0; }

uint32_t gpsUnixTime() {
    if (!gps.date.isValid() || !gps.time.isValid() || gps.date.year() < 2020) return 0;
    if (gps.time.age() > 5000) return 0;
    // Days since 1970-01-01 (Howard Hinnant's days_from_civil)
    int y = gps.date.year(), m = gps.date.month(), d = gps.date.day();
    y -= m <= 2;
    int era = y / 400, yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    uint32_t days = (uint32_t)(era * 146097 + doe - 719468);
    return days * 86400UL + gps.time.hour() * 3600UL + gps.time.minute() * 60UL + gps.time.second();
}

void positionUpdate() {
    // Parse GPS + debug (dump raw NMEA to serial)
    static unsigned long lastGpsDebug = 0;
    static int gpsCharsTotal = 0;
    static char nmeaBuf[120];
    static int nmeaPos = 0;
    while (gpsSerial.available() > 0) {
        char c = gpsSerial.read();
        gps.encode(c);
        gpsCharsTotal++;
        if (c == '$') nmeaPos = 0;
        if (nmeaPos < (int)sizeof(nmeaBuf) - 1) nmeaBuf[nmeaPos++] = c;
        if (c == '\n') {
            nmeaBuf[nmeaPos] = '\0';
            if (nmeaPos > 5) Serial.printf("NMEA: %s", nmeaBuf);
            nmeaPos = 0;
        }
    }
    if (millis() - lastGpsDebug > 10000) {
        lastGpsDebug = millis();
        Serial.printf("GPS: chars=%d sats=%d valid=%d lat=%.6f lon=%.6f\n",
                      gpsCharsTotal, gps.satellites.value(),
                      hasFix() ? 1 : 0,
                      gps.location.lat(), gps.location.lng());
    }

    sixcell_id_t cell = 0;
    if (hasFix() && sixcell_encode(curLat(), curLon(), cfg.cellLevel, &cell) == SIXCELL_OK) {
        if (cell != currentCell) sixcell_to_text(cell, currentCellText, sizeof(currentCellText));
    } else {
        cell = 0;
        currentCellText[0] = '\0';
    }
    currentCell = cell;

    static unsigned long lastZoneCheck = 0;
    static bool zoneChecked = false;
    if (!zoneChecked || millis() - lastZoneCheck >= 2000) {
        zoneChecked = true;
        lastZoneCheck = millis();
        currentZone = zoneNow();
    }
    // No places in the first 30 s after boot: a safe place known by its WiFi needs time to hear it
    placeActive = millis() > 30000 && goodFix() && currentZone < 0;
    if (placeActive && (placeId == 0 || distanceM(curLat(), curLon(), placeLat, placeLon) >= cfg.placeSpacingM))
        enterPlace(curLat(), curLon());
}

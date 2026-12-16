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
static uint16_t placeId = 0;      // last place started (0 = none yet)
static bool placeActive = false;
static double placeLat = 0, placeLon = 0;
char currentCellText[SIXCELL_TEXT_SIZE] = "";

void positionBegin() {
    gpsSerial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
}

bool hasFix() { return gps.location.isValid() && gps.location.age() < 5000; }
bool goodFix() { return hasFix() && gps.satellites.isValid() && gps.satellites.value() >= 6; }
uint16_t activePlace() { return placeActive ? placeId : 0; }
double curLat() { return hasFix() ? gps.location.lat() : 0.0; }
double curLon() { return hasFix() ? gps.location.lng() : 0.0; }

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
    if (millis() - lastZoneCheck >= 2000) {
        lastZoneCheck = millis();
        currentZone = zoneNow();
    }
    placeActive = goodFix() && currentZone < 0;
    if (placeActive && (placeId == 0 || distanceM(curLat(), curLon(), placeLat, placeLon) >= cfg.placeSpacingM)) {
        placeId = placeId == 0xFFFF ? 1 : placeId + 1;
        placeLat = curLat();
        placeLon = curLon();
        Serial.printf("Place %u at %.6f,%.6f (%d sats)\n", placeId, placeLat, placeLon, (int)gps.satellites.value());
    }
}

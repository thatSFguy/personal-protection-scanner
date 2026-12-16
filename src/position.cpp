#include "position.h"
#include "config.h"

// ESP32 RX (receives FROM GPS TX) = GPIO22, ESP32 TX (sends TO GPS RX) = GPIO27
static const int GPS_RX = 22;
static const int GPS_TX = 27;

static HardwareSerial gpsSerial(2);
TinyGPSPlus gps;

sixcell_id_t currentCell = 0;
char currentCellText[SIXCELL_TEXT_SIZE] = "";

void positionBegin() {
    gpsSerial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
}

bool hasFix() { return gps.location.isValid(); }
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
}

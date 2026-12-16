#pragma once
#include <Arduino.h>
#include <TinyGPS++.h>
#include <SixCell.h>

extern TinyGPSPlus gps;

// Current cell for our position (0 = no GPS fix; 0 is never a valid cell ID)
extern sixcell_id_t currentCell;
extern char currentCellText[SIXCELL_TEXT_SIZE];

void positionBegin();
// Read GPS bytes and update the current cell; call every loop
void positionUpdate();

bool hasFix();
double curLat();  // 0.0 without a fix
double curLon();

// UTC time from the GPS as Unix seconds, or 0 if the GPS has not reported a valid time
uint32_t gpsUnixTime();

// A fix good enough to count places: 6+ satellites (indoor fixes with fewer drift by hundreds of meters)
bool goodFix();

// Safe place we are in (index into zones), or -1
extern int currentZone;

// Places are based on our own movement: a new place starts when we are placeSpacingM
// from the last one, with a good fix and outside safe places. 0 = not counting now.
uint16_t activePlace();

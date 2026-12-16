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

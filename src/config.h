#pragma once
#include <Arduino.h>

#define FW_VERSION "v0.6-dev"

// --- Configuration (saved to /config.txt on SD) ---
struct Config {
    int cellLevel;       // SixCell (S2) level for the log and status bar, 10-24 (18 is about 35 m)
    int followGrids;     // Number of distinct places to trigger following alert
    int maxDevices;      // Max tracked devices in memory
    int channelHopMs;    // Channel hop interval in ms
    int bleScanInterval; // Seconds between BLE scans
    int dwellAlertMin;   // Minutes a tracker must stay near you before it alerts
    int brightness;      // Backlight, percent (10-100)
    int placeSpacingM;   // Meters you must move from the last place before a new place counts
    int orientation;     // TFT rotation: 0 portrait, 1 landscape, 2 portrait 180, 3 landscape 180
};
extern Config cfg;

const int CELL_LEVEL_MIN = 10;
const int CELL_LEVEL_MAX = 24;

// Level whose average cell edge is closest to `meters` (for v0.5 gridSize configs)
int levelForMeters(int meters);
void loadConfig();
void saveConfig();

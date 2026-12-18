#pragma once
#include <Arduino.h>

#define FW_VERSION "v0.6-dev"
#ifndef BOARD_NAME
#define BOARD_NAME "CYD"  // the XIAO build sets "XIAO"; reported by the serial "version" command
#endif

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
    int screenTimeoutS;  // Backlight off after this many seconds without a touch (0 = never)
    int buzzer;          // Alert sound on the SPEAKER connector: 0 off, 1 low, 2 high
    int followSpreadM;   // Places must span at least this many meters for a following alert
    int surveillanceAlerts;  // Alert when a Flock camera or Raven is nearby: 0 off, 1 on
};

// Choices for the screen timeout, in seconds (0 = never)
const int SCREEN_TIMEOUTS[] = {0, 15, 30, 60, 120, 300, 600};
const int SCREEN_TIMEOUT_COUNT = sizeof(SCREEN_TIMEOUTS) / sizeof(SCREEN_TIMEOUTS[0]);
extern Config cfg;

const int CELL_LEVEL_MIN = 10;
const int CELL_LEVEL_MAX = 24;

// Level whose average cell edge is closest to `meters` (for v0.5 gridSize configs)
int levelForMeters(int meters);
void loadConfig();
void saveConfig();

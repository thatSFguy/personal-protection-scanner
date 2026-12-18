#include "config.h"
#include "storage.h"
#include <SixCell.h>
#include <cmath>

#ifndef DEFAULT_BUZZER
#define DEFAULT_BUZZER 0  // the XIAO build starts at Low: it has no settings screen
#endif
Config cfg = { 18, 3, 150, 500, 5, 10, 100, 200, 0, 60, DEFAULT_BUZZER, 1500, 1 };  // portrait: GPS antenna up

int levelForMeters(int meters) {
    int best = CELL_LEVEL_MIN;
    for (int l = CELL_LEVEL_MIN; l <= CELL_LEVEL_MAX; l++) {
        if (fabs(sixcell_cell_size_m(l) - meters) < fabs(sixcell_cell_size_m(best) - meters)) best = l;
    }
    return best;
}

void loadConfig() {
    if (!storageReady || !files().exists("/config.txt")) return;
    File f = files().open("/config.txt", FILE_READ);
    if (!f) return;
    while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        int eq = line.indexOf('=');
        if (eq < 0) continue;
        String key = line.substring(0, eq);
        int val = line.substring(eq + 1).toInt();
        if (key == "cellLevel") cfg.cellLevel = constrain(val, CELL_LEVEL_MIN, CELL_LEVEL_MAX);
        else if (key == "gridSize") cfg.cellLevel = levelForMeters(val);  // v0.5 config
        else if (key == "followGrids") cfg.followGrids = constrain(val, 2, 20);
        else if (key == "maxDevices") cfg.maxDevices = constrain(val, 50, 500);
        else if (key == "channelHopMs") cfg.channelHopMs = constrain(val, 100, 5000);
        else if (key == "bleScanInterval") cfg.bleScanInterval = constrain(val, 2, 30);
        else if (key == "dwellAlertMin") cfg.dwellAlertMin = constrain(val, 2, 60);
        else if (key == "brightness") cfg.brightness = constrain(val, 10, 100);
        else if (key == "placeSpacingM") cfg.placeSpacingM = constrain(val, 100, 1000);
        else if (key == "orientation") cfg.orientation = constrain(val, 0, 3);
        else if (key == "screenTimeoutS") cfg.screenTimeoutS = constrain(val, 0, 3600);
        else if (key == "buzzer") cfg.buzzer = constrain(val, 0, 2);
        else if (key == "followSpreadM") cfg.followSpreadM = constrain(val, 300, 50000);
        else if (key == "surveillanceAlerts") cfg.surveillanceAlerts = val ? 1 : 0;
        else if (key == "flipScreen") cfg.orientation = val ? 3 : 1;  // early v0.6-dev config
    }
    f.close();
    Serial.printf("Config loaded: cell=L%d (~%.0fm) follow=%d maxDev=%d chHop=%dms ble=%ds dwell=%dmin\n",
                  cfg.cellLevel, sixcell_cell_size_m(cfg.cellLevel), cfg.followGrids, cfg.maxDevices, cfg.channelHopMs, cfg.bleScanInterval, cfg.dwellAlertMin);
}

void saveConfig() {
    if (!storageReady) return;
    File f = files().open("/config.txt", FILE_WRITE);
    if (!f) return;
    f.printf("cellLevel=%d\n", cfg.cellLevel);
    f.printf("followGrids=%d\n", cfg.followGrids);
    f.printf("maxDevices=%d\n", cfg.maxDevices);
    f.printf("channelHopMs=%d\n", cfg.channelHopMs);
    f.printf("bleScanInterval=%d\n", cfg.bleScanInterval);
    f.printf("dwellAlertMin=%d\n", cfg.dwellAlertMin);
    f.printf("brightness=%d\n", cfg.brightness);
    f.printf("placeSpacingM=%d\n", cfg.placeSpacingM);
    f.printf("orientation=%d\n", cfg.orientation);
    f.printf("screenTimeoutS=%d\n", cfg.screenTimeoutS);
    f.printf("buzzer=%d\n", cfg.buzzer);
    f.printf("followSpreadM=%d\n", cfg.followSpreadM);
    f.printf("surveillanceAlerts=%d\n", cfg.surveillanceAlerts);
    f.close();
}

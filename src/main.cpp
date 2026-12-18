// Personal Protection Scanner
// Scans WiFi (promiscuous mode) and BLE devices, logs JSON with GPS/S2 cell location,
// detects following via SixCell place tracking, alerts for flagged devices.
#include <Arduino.h>
#include "buzzer.h"
#include "config.h"
#include "lists.h"
#include "position.h"
#include "scanner.h"
#include "storage.h"
#include "tracker.h"
#include "ui.h"
#include "zones.h"

void setup() {
    Serial.begin(115200);
    Serial.printf("Protection Scanner %s starting...\n", FW_VERSION);
    positionBegin();
    uiBegin();
    buzzerBegin();

    if (!storageBegin()) {
        uiSplashLine((String(storageName()) + " failed!").c_str());
    } else {
        uiSplashLine((String(storageName()) + " OK").c_str());
        uiSplashLine(storageLogOpen() ? "Log file OK" : "Log file failed!");
    }

    scannerBegin();

    loadConfig();
    healthBoot();
    listsBegin();
    zonesBegin();

    Serial.printf("Free heap: %d\n", ESP.getFreeHeap());
    uiSplashDone();
    buzzerBoot();
}

void loop() {
    positionUpdate();
    uiUpdate();
    buzzerUpdate();
    scannerUpdate();
    storageSerialCommands();
    healthUpdate((int)latestDevices.size());
    delay(20);
}

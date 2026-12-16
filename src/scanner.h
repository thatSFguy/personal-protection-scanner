#pragma once
#include <Arduino.h>

// WiFi (promiscuous, management frames, channel hopping) and periodic BLE scans.
// Sightings go to processDevice().
extern uint8_t currentChannel;

void scannerBegin();
void scannerUpdate();
bool bleScanning();

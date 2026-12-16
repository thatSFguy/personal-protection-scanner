#pragma once
#include <Arduino.h>
#include <SixCell.h>

extern bool sdReady;

// Mount the SD card and open /devices.jsonl. Returns sdReady.
bool storageBegin();
bool storageLogOpen();

// Append one sighting to /devices.jsonl (cell 0 = no GPS fix, sigKey "" = no signature)
void logDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel,
               double lat, double lon, sixcell_id_t cell, const char* sigKey);

// Delete and reopen /devices.jsonl
void clearLog();

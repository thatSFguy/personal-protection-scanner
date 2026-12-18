#pragma once
#include <Arduino.h>
#include <SixCell.h>
#include <FS.h>

// Files live on the SD card (CYD) or in the board's own flash (XIAO, LittleFS)
fs::FS& files();
const char* storageName();   // "SD card" or "Flash"

extern bool storageReady;

// Mount the storage and open /devices.jsonl. Returns storageReady.
bool storageBegin();
bool storageLogOpen();
// The log stopped because storage is nearly full (flash only): copy it off and clear it
bool storageLogFull();
size_t storageLogSize();     // bytes in /devices.jsonl

// Append one sighting to /devices.jsonl (cell 0 = no GPS fix, sigKey "" = no signature)
void logDevice(const String& mac, const String& name, int rssi, bool isBLE, int channel,
               double lat, double lon, sixcell_id_t cell, const char* sigKey,
               int company = -1, int service = -1);

// Delete and reopen /devices.jsonl
void clearLog();

// Serial commands for copying files off the card without removing it:
//   ls           list files in / with sizes
//   cat <path>   print a file between "-----BEGIN <path> <size>-----" and "-----END <path>-----"
//   clearlog     delete /devices.jsonl (settings, lists and safe places are kept)
void storageSerialCommands();

// /health.txt: one line at boot (reset reason) and every 5 minutes (uptime, memory, devices)
void healthBoot();
void healthUpdate(int devices);

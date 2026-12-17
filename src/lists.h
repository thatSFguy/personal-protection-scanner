#pragma once
#include <Arduino.h>
#include <set>

// Whitelist: MACs that never alert. Flagged: MAC or name prefixes that alert at once.
extern std::set<String> ownDevices;
extern std::set<String> flaggedPrefixes;

bool isWhitelisted(const String& mac);

// Load both lists from SD, creating the default /flagged.txt on first boot
void listsBegin();
void listsReload();   // after the app replaced the files
void saveWhitelist();
void saveFlagged();

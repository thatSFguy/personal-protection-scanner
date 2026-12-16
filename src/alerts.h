#pragma once
#include <Arduino.h>

// Pending alert raised by the checks (consumed by the UI)
extern bool alertFlagged;
extern bool alertFollowing;
extern bool alertActive;   // alert screen is showing
extern String alertMac;
extern String alertName;
extern String alertReason;
extern int alertSpots;
extern bool alertIsBLE;

void checkAlert(const String& mac, const String& name, bool isBLE);
void checkFollowing(const String& mac, const String& name, bool isBLE);

// User actions on the current alert; both close it
void alertMonitorCurrent();    // re-alert only after 5 more places
void alertWhitelistCurrent();  // never alert again

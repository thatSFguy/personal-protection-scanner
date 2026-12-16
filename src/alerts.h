#pragma once
#include <Arduino.h>

struct DeviceInfo;

enum class AlertKind : uint8_t {
    None,
    Flagged,    // matches the flag list (MAC or name prefix)
    Following,  // seen in followGrids or more places
    Tracker,    // tracker signature that stayed near you (dwell) or moved with you
};

// Pending alert raised by the checks (consumed by the UI)
extern AlertKind pendingAlert;
extern bool alertActive;   // alert screen is showing
extern String alertMac;
extern String alertName;
extern String alertReason;
extern int alertSpots;
extern bool alertIsBLE;

// Run every alert check for a device just seen
void checkAlerts(const DeviceInfo& d);

// User actions on the current alert; both close it
void alertMonitorCurrent();    // re-alert only after 5 more places
void alertWhitelistCurrent();  // never alert again

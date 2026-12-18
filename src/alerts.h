#pragma once
#include <Arduino.h>

struct DeviceInfo;

enum class AlertKind : uint8_t {
    None,
    Flagged,    // matches the flag list (MAC or name prefix)
    Following,  // seen in followGrids or more places
    Tracker,    // tracker signature that stayed near you (dwell) or moved with you
    Surveillance,  // surveillance equipment nearby (Flock camera, Raven): once per power-up
};

struct AlertInfo {
    AlertKind kind;
    String mac;
    String name;
    String reason;
    bool isBLE;
    uint8_t score;
};

// Run every alert check for a device just seen; queues at most one alert per device
void checkAlerts(const DeviceInfo& d);

// The alert to show (oldest in the queue), or nullptr; and how many wait behind it
const AlertInfo* currentAlert();
int alertsWaiting();

// Actions on the current alert; each removes it from the queue
void alertDismiss();    // alert again after followGrids more places
void alertWatch();      // watch the device; alert again after 5 more places
void alertWhitelist();  // never alert again

// Device actions (also used from the device screens)
bool isWatched(const String& mac);
void setWatched(const String& mac, bool on);
void whitelistDevice(const String& mac);
bool isFlaggedDevice(const DeviceInfo& d);
void flagDevice(const String& mac);    // add the full MAC to the flag list

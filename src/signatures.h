#pragma once
// Built-in device signatures. Pure C++ so it can be tested on a PC.
//
// Trackers come from public Bluetooth SIG assigned numbers (company IDs and 16-bit member
// service UUIDs). Surveillance devices (Flock Safety cameras and their batteries, Raven gunshot
// detectors) come from public research and the IEEE MAC registry; see README "Surveillance
// devices" for the sources and how sure each one is.
#include <stdint.h>
#include <string>

enum class Confidence : uint8_t { None, Low, Medium, High };

struct Signature {
    const char* key;    // short id for logs, e.g. "findmy"
    const char* label;  // shown on screen
    Confidence conf;
    bool tracker;       // a tracking tag: dangerous when it stays with you
    bool surveillance;  // fixed surveillance equipment: reported, never "following"
};

const int SIG_NONE = -1;

// Signature for an id from the matchers, or nullptr for SIG_NONE
const Signature* signatureById(int id);

// mfr: raw manufacturer data (2-byte little-endian company ID first).
// uuids16: the advert's 16-bit service UUIDs and service data UUIDs.
// name: the advertised name, or nullptr. mac: "aa:bb:cc:dd:ee:ff" (any case), or nullptr.
int matchBleSignature(const std::string& mfr, const uint16_t* uuids16, int nUuids,
                      const char* name = nullptr, const char* mac = nullptr);

// WiFi: mac "AA:BB:CC:DD:EE:FF" (any case), ssid from a beacon, probe response or probe request
int matchWifiSignature(const char* mac, const char* ssid);

// True when a raw 6-byte address starts with a surveillance vendor's MAC prefix. Cheap enough
// for the WiFi sniffer callback, which keeps only those probe requests (phones send the rest).
bool surveillanceOui(const uint8_t* addr);

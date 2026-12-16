#pragma once
// Built-in BLE device signatures, from public Bluetooth SIG assigned numbers
// (company IDs and 16-bit member service UUIDs). Pure C++ so it can be tested on a PC.
#include <stdint.h>
#include <string>

enum class Confidence : uint8_t { None, Low, Medium, High };

struct Signature {
    const char* key;    // short id for logs, e.g. "findmy"
    const char* label;  // shown on screen
    Confidence conf;
    bool tracker;       // a tracking tag: dangerous when it stays with you
};

const int SIG_NONE = -1;

// Signature for an id from matchBleSignature(), or nullptr for SIG_NONE
const Signature* signatureById(int id);

// mfr: raw manufacturer data (2-byte little-endian company ID first).
// uuids16: the advert's 16-bit service UUIDs and service data UUIDs.
int matchBleSignature(const std::string& mfr, const uint16_t* uuids16, int nUuids);

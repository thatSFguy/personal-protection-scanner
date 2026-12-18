#include "signatures.h"
#include <ctype.h>
#include <string.h>

enum SigId { SIG_FINDMY = 0, SIG_TILE, SIG_SMARTTAG, SIG_FLOCK, SIG_PENGUIN, SIG_FLOCK_BLE, SIG_RAVEN, SIG_COUNT };

static const Signature SIGNATURES[SIG_COUNT] = {
    // Apple (company 0x004C), Find My payload type 0x12 with the 25-byte key:
    // sent by an AirTag or other Find My accessory that is away from its owner.
    // Near its owner it sends a 2-byte payload instead, which is not matched.
    {"findmy",   "Find My tag (away from owner)", Confidence::High,   true,  false},
    // Tile, Inc. member service UUIDs 0xFEED / 0xFEEC (also sent while with the owner)
    {"tile",     "Tile tracker",                  Confidence::Medium, true,  false},
    // Samsung service data UUID 0xFD5A: SmartTags, and probably Galaxy phones and
    // watches too (Samsung's Find network), so a match alone is weak evidence
    {"samsung",  "Samsung Find device",           Confidence::Low,    true,  false},
    // Flock Safety: the MAC prefix B4:1E:52 is registered to Flock Safety in the IEEE registry,
    // and Flock cameras name their service hotspot "Flock-" plus a hex ID
    {"flock",    "Flock Safety camera",           Confidence::High,   false, true},
    // Flock solar/battery packs, reported by the DeFlock community: BLE name "Penguin-" plus a
    // 10-digit serial, or "FS Ext Battery"
    {"penguin",  "Flock battery pack",            Confidence::Medium, false, true},
    // BLE company ID 0x09C8 (XUNTONG), or a name that is a bare 10-digit serial: reported on Flock
    // batteries, but XUNTONG makes modules for others too
    {"flockble", "Possible Flock device",         Confidence::Low,    false, true},
    // SoundThinking (ShotSpotter) Raven gunshot detector: custom 16-bit services 0x3100-0x3500
    // (GPS, power, network, upload, errors), from GainSec's research. Two or more must match.
    {"raven",    "Raven gunshot detector",        Confidence::High,   false, true},
};

const Signature* signatureById(int id) {
    return (id >= 0 && id < SIG_COUNT) ? &SIGNATURES[id] : nullptr;
}

// MAC prefixes registered to surveillance vendors (IEEE MA-L), first three bytes
static const uint8_t SURVEILLANCE_OUIS[][3] = {
    {0xB4, 0x1E, 0x52},  // Flock Safety
};
static const int OUI_COUNT = sizeof(SURVEILLANCE_OUIS) / sizeof(SURVEILLANCE_OUIS[0]);

bool surveillanceOui(const uint8_t* addr) {
    for (int i = 0; i < OUI_COUNT; i++) {
        if (memcmp(addr, SURVEILLANCE_OUIS[i], 3) == 0) return true;
    }
    return false;
}

static int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = (char)tolower((unsigned char)c);
    return (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1;
}

// Parse the first three bytes of "aa:bb:cc:..." (any case)
static bool macOui(const char* mac, uint8_t* out) {
    if (!mac || strlen(mac) < 8) return false;
    for (int i = 0; i < 3; i++) {
        int hi = hexDigit(mac[i * 3]), lo = hexDigit(mac[i * 3 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = (uint8_t)(hi << 4 | lo);
    }
    return true;
}

static bool startsWithNoCase(const char* s, const char* prefix) {
    for (; *prefix; s++, prefix++) {
        if (tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return false;
    }
    return true;
}

// The whole string is digits, between min and max of them
static bool allDigits(const char* s, int min, int max) {
    int n = 0;
    for (; *s; s++, n++) if (!isdigit((unsigned char)*s)) return false;
    return n >= min && n <= max;
}

// "Flock-" followed by 4 to 12 hex digits
static bool flockSsid(const char* ssid) {
    if (!ssid || !startsWithNoCase(ssid, "flock-")) return false;
    int n = 0;
    for (const char* p = ssid + 6; *p; p++, n++) if (hexDigit(*p) < 0) return false;
    return n >= 4 && n <= 12;
}

static bool ouiMatch(const char* mac) {
    uint8_t oui[3];
    return macOui(mac, oui) && surveillanceOui(oui);
}

int matchWifiSignature(const char* mac, const char* ssid) {
    if (ouiMatch(mac) || flockSsid(ssid)) return SIG_FLOCK;
    return SIG_NONE;
}

int matchBleSignature(const std::string& mfr, const uint16_t* uuids16, int nUuids,
                      const char* name, const char* mac) {
    if (mfr.size() >= 4) {
        uint16_t company = (uint8_t)mfr[0] | ((uint8_t)mfr[1] << 8);
        if (company == 0x004C && (uint8_t)mfr[2] == 0x12 && (uint8_t)mfr[3] == 0x19) {
            return SIG_FINDMY;
        }
    }
    int raven = 0;
    for (int i = 0; i < nUuids; i++) {
        if (uuids16[i] == 0xFEED || uuids16[i] == 0xFEEC) return SIG_TILE;
        if (uuids16[i] == 0xFD5A) return SIG_SMARTTAG;
        uint16_t u = uuids16[i];
        if (u >= 0x3100 && u <= 0x3500 && (u & 0xFF) == 0) raven++;  // 0x3100, 0x3200 ... 0x3500
    }
    if (raven >= 2) return SIG_RAVEN;
    if (ouiMatch(mac)) return SIG_FLOCK;
    if (name && *name) {
        if (startsWithNoCase(name, "penguin-") && allDigits(name + 8, 8, 12)) return SIG_PENGUIN;
        if (startsWithNoCase(name, "fs ext battery")) return SIG_PENGUIN;
        if (flockSsid(name)) return SIG_FLOCK;
    }
    if (mfr.size() >= 2 && ((uint8_t)mfr[0] | ((uint8_t)mfr[1] << 8)) == 0x09C8) return SIG_FLOCK_BLE;
    if (name && allDigits(name, 10, 10)) return SIG_FLOCK_BLE;
    return SIG_NONE;
}

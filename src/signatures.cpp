#include "signatures.h"

enum SigId { SIG_FINDMY = 0, SIG_TILE, SIG_SMARTTAG, SIG_COUNT };

static const Signature SIGNATURES[SIG_COUNT] = {
    // Apple (company 0x004C), Find My payload type 0x12 with the 25-byte key:
    // sent by an AirTag or other Find My accessory that is away from its owner.
    // Near its owner it sends a 2-byte payload instead, which is not matched.
    {"findmy",   "Find My tag (away from owner)", Confidence::High,   true},
    // Tile, Inc. member service UUIDs 0xFEED / 0xFEEC (also sent while with the owner)
    {"tile",     "Tile tracker",                  Confidence::Medium, true},
    // Samsung service data UUID 0xFD5A: SmartTags, and probably Galaxy phones and
    // watches too (Samsung's Find network), so a match alone is weak evidence
    {"samsung",  "Samsung Find device",           Confidence::Low,    true},
};

const Signature* signatureById(int id) {
    return (id >= 0 && id < SIG_COUNT) ? &SIGNATURES[id] : nullptr;
}

int matchBleSignature(const std::string& mfr, const uint16_t* uuids16, int nUuids) {
    if (mfr.size() >= 4) {
        uint16_t company = (uint8_t)mfr[0] | ((uint8_t)mfr[1] << 8);
        if (company == 0x004C && (uint8_t)mfr[2] == 0x12 && (uint8_t)mfr[3] == 0x19) {
            return SIG_FINDMY;
        }
    }
    for (int i = 0; i < nUuids; i++) {
        if (uuids16[i] == 0xFEED || uuids16[i] == 0xFEEC) return SIG_TILE;
        if (uuids16[i] == 0xFD5A) return SIG_SMARTTAG;
    }
    return SIG_NONE;
}

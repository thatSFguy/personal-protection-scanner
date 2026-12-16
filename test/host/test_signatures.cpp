// Host test for the BLE signature matcher:
//   g++ -std=c++17 -I src test/host/test_signatures.cpp src/signatures.cpp -o /tmp/t && /tmp/t
#include "signatures.h"
#include <cstdio>
#include <cstring>

static int fails = 0;
static void expect(const char* what, int got, int want) {
    if (got != want) { printf("FAIL %s: got %d want %d\n", what, got, want); fails++; }
    else printf("ok   %s\n", what);
}
static std::string bytes(std::initializer_list<int> b) { std::string s; for (int x : b) s += (char)x; return s; }

int main() {
    int findmy = matchBleSignature(bytes({0x4C, 0x00, 0x12, 0x19, 0x10, 0x00}), nullptr, 0);
    expect("Find My away from owner", findmy, 0);
    expect("Find My signature is a High tracker",
           signatureById(findmy)->conf == Confidence::High && signatureById(findmy)->tracker, 1);
    expect("Find My near owner (2-byte) ignored", matchBleSignature(bytes({0x4C, 0x00, 0x12, 0x02, 0x00, 0x00}), nullptr, 0), SIG_NONE);
    expect("Apple other type ignored", matchBleSignature(bytes({0x4C, 0x00, 0x10, 0x05, 0x01}), nullptr, 0), SIG_NONE);
    expect("other company 0x12 0x19 ignored", matchBleSignature(bytes({0x06, 0x00, 0x12, 0x19}), nullptr, 0), SIG_NONE);
    expect("short manufacturer data", matchBleSignature(bytes({0x4C, 0x00}), nullptr, 0), SIG_NONE);
    uint16_t tile[] = {0x180F, 0xFEED};
    expect("Tile FEED", signatureById(matchBleSignature("", tile, 2)) == signatureById(1), 1);
    uint16_t tile2[] = {0xFEEC};
    expect("Tile FEEC", matchBleSignature("", tile2, 1), 1);
    uint16_t tag[] = {0xFD5A};
    expect("Samsung FD5A", matchBleSignature("", tag, 1), 2);
    uint16_t none[] = {0x180F, 0x180A};
    expect("battery/device info only", matchBleSignature("", none, 2), SIG_NONE);
    expect("signatureById(SIG_NONE)", signatureById(SIG_NONE) == nullptr, 1);
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}

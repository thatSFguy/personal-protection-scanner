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

    // Surveillance equipment
    auto key = [](int id) { const Signature* s = signatureById(id); return std::string(s ? s->key : "-"); };
    auto is = [&](const char* what, int id, const char* want) { expect(what, key(id) == want, 1); };
    is("Flock OUI over WiFi", matchWifiSignature("B4:1E:52:12:34:56", ""), "flock");
    is("Flock OUI lower case", matchWifiSignature("b4:1e:52:12:34:56", nullptr), "flock");
    is("Flock hotspot SSID", matchWifiSignature("02:11:22:33:44:55", "Flock-A1B2C3"), "flock");
    is("other SSID", matchWifiSignature("02:11:22:33:44:55", "Flockhart Family"), "-");
    is("Flock- with non-hex", matchWifiSignature("02:11:22:33:44:55", "Flock-Party"), "-");
    is("plain AP", matchWifiSignature("AC:84:C6:01:02:03", "NETGEAR42"), "-");
    expect("Flock is surveillance, not tracker",
           signatureById(matchWifiSignature("B4:1E:52:00:00:01", ""))->surveillance &&
           !signatureById(matchWifiSignature("B4:1E:52:00:00:01", ""))->tracker, 1);
    uint8_t flockAddr[] = {0xB4, 0x1E, 0x52, 1, 2, 3}, otherAddr[] = {0xB4, 0x1E, 0x53, 1, 2, 3};
    expect("surveillanceOui Flock", surveillanceOui(flockAddr), 1);
    expect("surveillanceOui other", surveillanceOui(otherAddr), 0);
    is("Penguin battery name", matchBleSignature("", nullptr, 0, "Penguin-1234567890", "5a:01:02:03:04:05"), "penguin");
    is("FS Ext Battery", matchBleSignature("", nullptr, 0, "FS Ext Battery", nullptr), "penguin");
    is("Penguin without serial", matchBleSignature("", nullptr, 0, "Penguin-Club", nullptr), "-");
    is("bare 10-digit name", matchBleSignature("", nullptr, 0, "1234567890", nullptr), "flockble");
    is("9-digit name", matchBleSignature("", nullptr, 0, "123456789", nullptr), "-");
    is("XUNTONG company", matchBleSignature(bytes({0xC8, 0x09, 0x01}), nullptr, 0, "", nullptr), "flockble");
    is("Flock OUI over BLE", matchBleSignature("", nullptr, 0, "", "b4:1e:52:aa:bb:cc"), "flock");
    uint16_t raven[] = {0x180A, 0x3100, 0x3200, 0x3300};
    is("Raven services", matchBleSignature("", raven, 4), "raven");
    uint16_t ravenOne[] = {0x180A, 0x3100};
    is("one Raven-range service only", matchBleSignature("", ravenOne, 2), "-");
    uint16_t notRaven[] = {0x3101, 0x3150, 0x3600};
    is("near-miss UUIDs", matchBleSignature("", notRaven, 3), "-");
    is("Find My still wins", matchBleSignature(bytes({0x4C, 0x00, 0x12, 0x19, 0x10}), nullptr, 0, "1234567890", nullptr), "findmy");
    expect("trackers are not surveillance", signatureById(findmy)->surveillance, 0);
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}

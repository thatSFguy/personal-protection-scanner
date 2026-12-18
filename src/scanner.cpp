#include "scanner.h"
#include "config.h"
#include "lists.h"
#include "signatures.h"
#include "tracker.h"
#include "zones.h"
#include "ui.h"
#include <WiFi.h>
#include "esp_wifi.h"
#include "esp_wifi_types.h"
#include <NimBLEDevice.h>

#define MAX_CHANNEL 13
uint8_t currentChannel = 1;
static unsigned long lastChannelHop = 0;

static NimBLEScan* pBLEScan;

// Scan state machine (BLE only - WiFi is continuous via promiscuous mode)
enum ScanPhase { IDLE, BLE_SCANNING, BLE_DONE };
static ScanPhase scanPhase = IDLE;
static unsigned long lastScanStart = 0;
static volatile bool bleScanComplete = false;

// Ring buffer for sniffed WiFi devices (single producer / single consumer)
struct SniffedDevice {
    char mac[18];
    char name[33];
    int rssi;
    uint8_t channel;
    bool probe;  // a probe request (a client looking for networks), not an access point
};
#define SNIFF_BUF_SIZE 32
static volatile SniffedDevice sniffBuffer[SNIFF_BUF_SIZE];
static volatile int sniffWriteIdx = 0;
static volatile int sniffReadIdx = 0;

// Hex lookup for MAC formatting (no snprintf in callback)
static const char HEX_CHARS[] = "0123456789ABCDEF";

static void byteToHex(uint8_t b, char* out) {
    out[0] = HEX_CHARS[b >> 4];
    out[1] = HEX_CHARS[b & 0x0F];
}

static void formatMac(const uint8_t* addr, char* out) {
    for (int i = 0; i < 6; i++) {
        byteToHex(addr[i], &out[i * 3]);
        if (i < 5) out[i * 3 + 2] = ':';
    }
    out[17] = '\0';
}

// --- WiFi sniffer callback (runs on core 0 WiFi task) ---
static void wifiSnifferCallback(void* buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT) return;

    const wifi_promiscuous_pkt_t* pkt = (wifi_promiscuous_pkt_t*)buf;
    const uint8_t* payload = pkt->payload;
    int len = pkt->rx_ctrl.sig_len;
    if (len < 24) return;

    uint8_t subtype = (payload[0] >> 4) & 0x0F;
    // Beacons and probe responses (access points). Probe requests are what phones send while
    // looking for networks, so they are skipped, except from surveillance vendors' MAC prefixes:
    // Flock cameras send probe requests on every channel while looking for their uplink.
    bool probe = subtype == 4;
    if (subtype != 8 && subtype != 5 && !(probe && surveillanceOui(&payload[10]))) return;

    char mac[18];
    formatMac(&payload[10], mac);

    char ssid[33] = {0};
    int tagOffset = probe ? 24 : 36;  // probe requests have no fixed fields before the tags
    if (tagOffset < len) {
        if (payload[tagOffset] == 0 && tagOffset + 1 < len) {
            uint8_t ssidLen = payload[tagOffset + 1];
            if (ssidLen > 0 && ssidLen <= 32 && tagOffset + 2 + (int)ssidLen <= len) {
                memcpy(ssid, &payload[tagOffset + 2], ssidLen);
                ssid[ssidLen] = '\0';
            }
        }
    }

    int nextWrite = (sniffWriteIdx + 1) % SNIFF_BUF_SIZE;
    if (nextWrite != sniffReadIdx) {
        SniffedDevice* slot = (SniffedDevice*)&sniffBuffer[sniffWriteIdx];
        memcpy(slot->mac, mac, 18);
        memcpy(slot->name, ssid, 33);
        slot->rssi = pkt->rx_ctrl.rssi;
        slot->channel = pkt->rx_ctrl.channel;
        slot->probe = probe;
        sniffWriteIdx = nextWrite;
    }
}

static void bleScanCB(NimBLEScanResults results) {
    bleScanComplete = true;
}

void scannerBegin() {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();

    esp_wifi_set_promiscuous_rx_cb(wifiSnifferCallback);
    wifi_promiscuous_filter_t filter = { .filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT };
    esp_wifi_set_promiscuous_filter(&filter);
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);
    Serial.println("Promiscuous mode enabled (mgmt only)");

    NimBLEDevice::init("");
    pBLEScan = NimBLEDevice::getScan();
    pBLEScan->setActiveScan(true);
    pBLEScan->setInterval(100);
    pBLEScan->setWindow(99);
}

bool bleScanning() {
    return scanPhase == BLE_SCANNING;
}

static void processBleResults() {
    NimBLEScanResults results = pBLEScan->getResults();
    int count = results.getCount();
    for (int i = 0; i < count; ++i) {
        NimBLEAdvertisedDevice dev = results.getDevice(i);
        String mac = String(dev.getAddress().toString().c_str());
        if (isWhitelisted(mac)) continue;
        String name = String(dev.getName().c_str());
        int rssi = dev.getRSSI();

        // 16-bit service UUIDs and service data UUIDs, for signature matching
        uint16_t uuids[8];
        int nUuids = 0;
        for (int u = 0; u < dev.getServiceUUIDCount() && nUuids < 8; u++) {
            NimBLEUUID id = dev.getServiceUUID(u);
            if (id.bitSize() == 128) id.to16();  // 128-bit form of a 16-bit UUID (Bluetooth base)
            if (id.bitSize() == 16) uuids[nUuids++] = id.getNative()->u16.value;
        }
        for (int u = 0; u < dev.getServiceDataCount() && nUuids < 8; u++) {
            NimBLEUUID id = dev.getServiceDataUUID(u);
            if (id.bitSize() == 128) id.to16();
            if (id.bitSize() == 16) uuids[nUuids++] = id.getNative()->u16.value;
        }
        std::string mfr = dev.haveManufacturerData() ? dev.getManufacturerData() : std::string();
        int sig = matchBleSignature(mfr, uuids, nUuids, name.c_str(), mac.c_str());
        // Bluetooth SIG company ID (first two bytes of manufacturer data, little-endian) and the
        // first 16-bit service UUID: logged so the viewer can name the maker even for random addresses
        int company = mfr.size() >= 2 ? ((uint8_t)mfr[0] | ((uint8_t)mfr[1] << 8)) : -1;
        int service = nUuids > 0 ? uuids[0] : -1;

        processDevice(mac, name, rssi, true, 0, sig, company, service);
    }
}

void scannerUpdate() {
    // Channel hopping
    if (millis() - lastChannelHop >= (unsigned long)cfg.channelHopMs) {
        lastChannelHop = millis();
        currentChannel++;
        if (currentChannel > MAX_CHANNEL) currentChannel = 1;
        esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);
    }

    // Process sniffed WiFi devices from ring buffer
    int processed = 0;
    while (sniffReadIdx != sniffWriteIdx && processed < 8) {
        volatile SniffedDevice* slot = &sniffBuffer[sniffReadIdx];
        String mac = String((const char*)slot->mac);
        String name = String((const char*)slot->name);
        int rssi = slot->rssi;
        uint8_t channel = slot->channel;
        bool probe = slot->probe;
        sniffReadIdx = (sniffReadIdx + 1) % SNIFF_BUF_SIZE;
        processed++;

        if (!probe) noteAccessPoint(mac, rssi);  // landmarks for safe places, whitelisted or not
        if (isWhitelisted(mac)) continue;
        processDevice(mac, name, rssi, false, channel, matchWifiSignature(mac.c_str(), name.c_str()));
    }

    // BLE scan state machine
    switch (scanPhase) {
        case IDLE:
            if (millis() - lastScanStart > (unsigned long)(cfg.bleScanInterval * 1000)) {
                esp_wifi_set_promiscuous(false);
                bleScanComplete = false;
                pBLEScan->start(2, bleScanCB, false);
                scanPhase = BLE_SCANNING;
                lastScanStart = millis();
            }
            break;
        case BLE_SCANNING:
            if (bleScanComplete) scanPhase = BLE_DONE;
            break;
        case BLE_DONE:
            processBleResults();
            pBLEScan->clearResults();
            esp_wifi_set_promiscuous(true);
            uiRequestRedraw();
            scanPhase = IDLE;
            break;
    }
}

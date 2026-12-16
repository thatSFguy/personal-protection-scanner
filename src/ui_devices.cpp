// Devices: list sorted by score with filters; Device detail with actions.
#include "ui_core.h"
#include "ui_screens.h"
#include "alerts.h"
#include "config.h"
#include "signatures.h"
#include "tracker.h"
#include <algorithm>
#include <vector>

namespace {

// ---------- Devices list ----------

const char* FILTERS[4] = {"All", "WiFi", "BLE", "Watch"};
const int ROWS = 6, ROW_H = 25, LIST_Y = CONTENT_Y + 30, LIST_W = 278;

Rect chipRect(int i) { return {(int16_t)(2 + i * 69), CONTENT_Y + 2, 67, 26}; }

struct DevicesScreen : Screen {
    int filter = 0;
    int page = 0;
    String rowMacs[ROWS];

    int tab() const override { return 1; }

    bool passes(const DeviceInfo& d) const {
        switch (filter) {
            case 1: return !d.isBLE;
            case 2: return d.isBLE;
            case 3: return isWatched(d.mac);
            default: return true;
        }
    }

    void draw(bool full) override {
        std::vector<const DeviceInfo*> devs;
        devs.reserve(latestDevices.size());
        for (auto& p : latestDevices) if (passes(p.second)) devs.push_back(&p.second);
        std::sort(devs.begin(), devs.end(), [](const DeviceInfo* a, const DeviceInfo* b) {
            if (a->score != b->score) return a->score > b->score;
            return a->rssi > b->rssi;
        });
        int pages = std::max(1, ((int)devs.size() + ROWS - 1) / ROWS);
        if (page >= pages) page = pages - 1;

        if (full) {
            for (int i = 0; i < 4; i++) {
                bool on = i == filter;
                drawButton(tft, chipRect(i), FILTERS[i], on ? Col::INFO : Col::PANEL, on ? TFT_BLACK : Col::TEXT, 2);
            }
        }
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(Col::MUTED, Col::BG);
        tft.setTextPadding(40);
        tft.drawNumber(devs.size(), 300, CONTENT_Y + 15, 2);
        tft.setTextPadding(0);
        tft.setTextDatum(TL_DATUM);
        drawPageButtons(page > 0, page < pages - 1);

        for (int r = 0; r < ROWS; r++) {
            int idx = page * ROWS + r;
            const DeviceInfo* d = idx < (int)devs.size() ? devs[idx] : nullptr;
            rowMacs[r] = d ? d->mac : String();
            drawRow(r, d);
        }
    }

    void drawRow(int r, const DeviceInfo* d) {
        strip.fillSprite(Col::BG);
        if (d) {
            uint16_t bg = (r % 2) ? Col::BG : Col::PANEL;
            strip.fillRect(0, 0, LIST_W, ROW_H, bg);
            if (isWatched(d->mac)) strip.fillRect(0, 0, 3, ROW_H, Col::WARN);
            drawScoreBadge(strip, 22, ROW_H / 2, d->score);
            strip.setTextColor(d->isBLE ? Col::INFO : Col::OK, bg);
            strip.drawString(d->isBLE ? "B" : "W", 44, 5, 2);
            strip.setTextColor(isFlaggedDevice(*d) ? Col::ALERT : Col::TEXT, bg);
            strip.drawString(fitText(strip, d->name, 118, 2), 58, 5, 2);

            char buf[12];
            strip.setTextColor(Col::MUTED, bg);
            snprintf(buf, sizeof(buf), "%dp", d->places);
            strip.drawString(buf, 182, 5, 2);
            fmtDwell(d->dwellSec(), buf, sizeof(buf));
            strip.drawString(buf, 210, 5, 2);
            strip.setTextDatum(TR_DATUM);
            strip.drawNumber(d->rssi, LIST_W - 4, 5, 2);
            strip.setTextDatum(TL_DATUM);
        } else if (r == 0) {
            strip.setTextColor(Col::MUTED, Col::BG);
            strip.drawString(filter == 3 ? "No watched devices" : "No devices yet", 10, 5, 2);
        }
        strip.pushSprite(0, LIST_Y + r * ROW_H, 0, 0, LIST_W, ROW_H);
    }

    void touch(int x, int y) override {
        for (int i = 0; i < 4; i++) {
            if (chipRect(i).hit(x, y)) {
                if (i != filter) { filter = i; page = 0; uiInvalidate(); }
                return;
            }
        }
        if (PAGE_UP.hit(x, y)) { if (page > 0) { page--; draw(false); } return; }
        if (PAGE_DOWN.hit(x, y)) { page++; draw(false); return; }
        if (x < LIST_W && y >= LIST_Y) {
            int r = (y - LIST_Y) / ROW_H;
            if (r >= 0 && r < ROWS && rowMacs[r].length()) uiShowDetail(rowMacs[r]);
        }
    }
};

// ---------- Device detail ----------

const Rect BTN_WL    = {0,   196, 80, 44};
const Rect BTN_WATCH = {80,  196, 80, 44};
const Rect BTN_FLAG  = {160, 196, 80, 44};
const Rect BTN_BACK  = {240, 196, 80, 44};

// WiFi MACs with the locally administered bit set are randomized
bool randomizedMac(const String& mac) {
    if (mac.length() < 2) return false;
    char c = toupper(mac[1]);
    return c == '2' || c == '6' || c == 'A' || c == 'E';
}

struct DetailScreen : Screen {
    int tab() const override { return -1; }

    const DeviceInfo* device() const {
        auto it = latestDevices.find(detailMac);
        return it == latestDevices.end() ? nullptr : &it->second;
    }

    void line(int i, const String& text, uint16_t color = Col::TEXT) {
        tft.setTextColor(color, Col::BG);
        tft.setTextPadding(SCREEN_W - 12);
        tft.drawString(fitText(tft, text, SCREEN_W - 12, 2), 6, 60 + i * 22, 2);
        tft.setTextPadding(0);
    }

    void draw(bool full) override {
        const DeviceInfo* d = device();
        if (!d) {
            if (full) {
                line(0, "This device is no longer tracked.", Col::MUTED);
                drawButton(tft, BTN_BACK, "Back", Col::PANEL2, Col::TEXT, 2);
            }
            return;
        }
        if (full) {
            tft.setTextColor(Col::TEXT, Col::BG);
            tft.drawString(fitText(tft, d->name, 260, 4), 6, CONTENT_Y + 8, 4);
        }
        drawScoreBadge(tft, SCREEN_W - 26, CONTENT_Y + 20, d->score);

        String id = d->mac;
        if (!d->isBLE && randomizedMac(d->mac)) id += "  (randomized)";
        line(0, id, Col::MUTED);
        line(1, d->isBLE ? String("BLE   RSSI ") + d->rssi + " dBm"
                         : String("WiFi ch ") + d->channel + "   RSSI " + d->rssi + " dBm");

        char dwell[12], ago[12];
        fmtDwell(d->dwellSec(), dwell, sizeof(dwell));
        fmtDwell((millis() - d->lastSeen) / 1000, ago, sizeof(ago));
        line(2, String("Places ") + d->places + " (alert at " + cfg.followGrids + ")   Near you " + dwell);
        line(3, String("Last seen ") + ago + " ago", Col::MUTED);

        const Signature* s = signatureById(d->sig);
        line(4, s ? String("Signature: ") + s->label : String("Signature: none"), s ? Col::WARN : Col::MUTED);

        String status = isFlaggedDevice(*d) ? "On the flag list" : isWatched(d->mac) ? "Watched" : "";
        line(5, status, isFlaggedDevice(*d) ? Col::ALERT : Col::WARN);

        if (full) {
            bool watched = isWatched(d->mac);
            drawButton(tft, BTN_WL, "Whitelist", Col::OK, TFT_BLACK, 2);
            drawButton(tft, BTN_WATCH, watched ? "Unwatch" : "Watch", Col::WARN, TFT_BLACK, 2);
            drawButton(tft, BTN_FLAG, "Flag", Col::ALERT, TFT_BLACK, 2);
            drawButton(tft, BTN_BACK, "Back", Col::PANEL2, Col::TEXT, 2);
        }
    }

    void touch(int x, int y) override {
        if (BTN_BACK.hit(x, y)) { uiBack(); return; }
        const DeviceInfo* d = device();
        if (!d) return;
        String mac = d->mac;
        if (BTN_WL.hit(x, y)) { whitelistDevice(mac); uiBack(); }
        else if (BTN_WATCH.hit(x, y)) { setWatched(mac, !isWatched(mac)); uiInvalidate(); }
        else if (BTN_FLAG.hit(x, y)) { if (!isFlaggedDevice(*d)) flagDevice(mac); uiInvalidate(); }
    }
};

DevicesScreen devices;
DetailScreen detail;
}  // namespace

Screen& devicesScreen = devices;
Screen& detailScreen = detail;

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

struct DevicesScreen : Screen {
    int filter = 0;
    int page = 0;
    String rowMacs[MAX_ROWS];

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
        int rows = listRows();
        int pages = std::max(1, ((int)devs.size() + rows - 1) / rows);
        if (page >= pages) page = pages - 1;

        if (full) {
            for (int i = 0; i < 4; i++) {
                bool on = i == filter;
                drawButton(tft, chipRect(i, 4), FILTERS[i], on ? Col::INFO : Col::PANEL, on ? TFT_BLACK : Col::TEXT, 2);
            }
        }
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(Col::MUTED, Col::BG);
        tft.setTextPadding(38);
        tft.drawNumber(devs.size(), SCREEN_W - 20, CONTENT_Y + 15, 2);
        tft.setTextPadding(0);
        tft.setTextDatum(TL_DATUM);
        drawPageButtons(page > 0, page < pages - 1);

        for (int r = 0; r < rows; r++) {
            int idx = page * rows + r;
            const DeviceInfo* d = idx < (int)devs.size() ? devs[idx] : nullptr;
            rowMacs[r] = d ? d->mac : String();
            drawRow(r, d);
        }
    }

    void drawRow(int r, const DeviceInfo* d) {
        int w = listW();
        strip.fillSprite(Col::BG);
        if (d) {
            uint16_t bg = (r % 2) ? Col::BG : Col::PANEL;
            strip.fillRect(0, 0, w, ROW_H, bg);
            if (isWatched(d->mac)) strip.fillRect(0, 0, 3, ROW_H, Col::WARN);
            drawScoreBadge(strip, 22, ROW_H / 2, d->score);
            strip.setTextColor(d->isBLE ? Col::INFO : Col::OK, bg);
            strip.drawString(d->isBLE ? "B" : "W", 44, 5, 2);

            // Right-hand columns: places always; dwell and RSSI when there is room
            char buf[12];
            int nameRight = w - 30;
            strip.setTextColor(Col::MUTED, bg);
            strip.setTextDatum(TR_DATUM);
            if (!portrait()) {
                strip.drawNumber(d->rssi, w - 4, 5, 2);
                fmtDwell(d->dwellSec(), buf, sizeof(buf));
                strip.drawString(buf, w - 40, 5, 2);
                snprintf(buf, sizeof(buf), "%dp", d->places);
                strip.drawString(buf, w - 76, 5, 2);
                nameRight = w - 100;
            } else {
                snprintf(buf, sizeof(buf), "%dp", d->places);
                strip.drawString(buf, w - 4, 5, 2);
            }
            strip.setTextDatum(TL_DATUM);
            strip.setTextColor(isFlaggedDevice(*d) ? Col::ALERT : Col::TEXT, bg);
            strip.drawString(fitText(strip, d->name, nameRight - 58, 2), 58, 5, 2);
        } else if (r == 0) {
            strip.setTextColor(Col::MUTED, Col::BG);
            strip.drawString(filter == 3 ? "No watched devices" : "No devices yet", 10, 5, 2);
        }
        strip.pushSprite(0, listY() + r * ROW_H, 0, 0, w, ROW_H);
    }

    void touch(int x, int y) override {
        for (int i = 0; i < 4; i++) {
            if (chipRect(i, 4).hit(x, y)) {
                if (i != filter) { filter = i; page = 0; uiInvalidate(); }
                return;
            }
        }
        if (pageUpRect().hit(x, y)) { if (page > 0) { page--; draw(false); } return; }
        if (pageDownRect().hit(x, y)) { page++; draw(false); return; }
        if (x < listW() && y >= listY()) {
            int r = (y - listY()) / ROW_H;
            if (r >= 0 && r < listRows() && rowMacs[r].length()) uiShowDetail(rowMacs[r]);
        }
    }
};

// ---------- Device detail ----------

Rect actionButton(int i) {
    int w = SCREEN_W / 4;
    return {(int16_t)(i * w), (int16_t)(SCREEN_H - 44), (int16_t)(i == 3 ? SCREEN_W - 3 * w : w), 44};
}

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
                drawButton(tft, actionButton(3), "Back", Col::PANEL2, Col::TEXT, 2);
            }
            return;
        }
        if (full) {
            tft.setTextColor(Col::TEXT, Col::BG);
            tft.drawString(fitText(tft, d->name, SCREEN_W - 60, 4), 6, CONTENT_Y + 8, 4);
        }
        drawScoreBadge(tft, SCREEN_W - 26, CONTENT_Y + 20, d->score);

        String id = d->mac;
        if (!d->isBLE && randomizedMac(d->mac)) id += portrait() ? " (rand)" : "  (randomized)";
        char dwell[12], ago[12];
        fmtDwell(d->dwellSec(), dwell, sizeof(dwell));
        fmtDwell((millis() - d->lastSeen) / 1000, ago, sizeof(ago));
        String places = String("Places ") + d->places + " (alert at " + cfg.followGrids + ")";
        String near = String("Near you ") + dwell;
        const Signature* s = signatureById(d->sig);
        bool flagged = isFlaggedDevice(*d);

        int i = 0;
        line(i++, id, Col::MUTED);
        line(i++, d->isBLE ? String("BLE   RSSI ") + d->rssi + " dBm"
                           : String("WiFi ch ") + d->channel + "   RSSI " + d->rssi + " dBm");
        if (portrait()) {
            line(i++, places);
            line(i++, near);
        } else {
            line(i++, places + "   " + near);
        }
        line(i++, String("Last seen ") + ago + " ago", Col::MUTED);
        line(i++, s ? String("Signature: ") + s->label : String("Signature: none"), s ? Col::WARN : Col::MUTED);
        line(i++, flagged ? "On the flag list" : isWatched(d->mac) ? "Watched" : "", flagged ? Col::ALERT : Col::WARN);

        if (full) {
            bool watched = isWatched(d->mac);
            drawButton(tft, actionButton(0), "Whitelist", Col::OK, TFT_BLACK, 2);
            drawButton(tft, actionButton(1), watched ? "Unwatch" : "Watch", Col::WARN, TFT_BLACK, 2);
            drawButton(tft, actionButton(2), "Flag", Col::ALERT, TFT_BLACK, 2);
            drawButton(tft, actionButton(3), "Back", Col::PANEL2, Col::TEXT, 2);
        }
    }

    void touch(int x, int y) override {
        if (actionButton(3).hit(x, y)) { uiBack(); return; }
        const DeviceInfo* d = device();
        if (!d) return;
        String mac = d->mac;
        if (actionButton(0).hit(x, y)) { whitelistDevice(mac); uiBack(); }
        else if (actionButton(1).hit(x, y)) { setWatched(mac, !isWatched(mac)); uiInvalidate(); }
        else if (actionButton(2).hit(x, y)) { if (!isFlaggedDevice(*d)) flagDevice(mac); uiInvalidate(); }
    }
};

DevicesScreen devices;
DetailScreen detail;
}  // namespace

Screen& devicesScreen = devices;
Screen& detailScreen = detail;

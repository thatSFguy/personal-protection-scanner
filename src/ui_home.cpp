// Home: overall status tile and the 3 highest-scoring devices.
// Landscape: tile left, cards right. Portrait: tile on top, cards below.
#include "ui_core.h"
#include "ui_screens.h"
#include "alerts.h"
#include "signatures.h"
#include "tracker.h"
#include "position.h"
#include "zones.h"
#include <algorithm>
#include <vector>

namespace {

const int CARD_H = 48;

Rect tileRect() {
    return portrait() ? Rect{4, CONTENT_Y + 4, (int16_t)(SCREEN_W - 8), 78}
                      : Rect{4, CONTENT_Y + 4, 150, (int16_t)(CONTENT_H - 8)};
}
int cardsX() { return portrait() ? 4 : 160; }
int cardsW() { return portrait() ? SCREEN_W - 8 : SCREEN_W - 164; }
int headerY() { return portrait() ? CONTENT_Y + 86 : CONTENT_Y + 4; }
Rect cardRect(int i) {
    return {(int16_t)cardsX(), (int16_t)(headerY() + 18 + i * (CARD_H + 4)), (int16_t)cardsW(), CARD_H};
}

enum class Level { Clear, Watching, Alert };

struct HomeScreen : Screen {
    String topMacs[3];
    Level shownLevel = Level::Clear;
    bool tileDrawn = false;

    int tab() const override { return 0; }

    void draw(bool full) override {
        int wifi = 0, ble = 0, watchedCount = 0, maxScore = 0;
        std::vector<const DeviceInfo*> devs;
        devs.reserve(latestDevices.size());
        for (auto& p : latestDevices) {
            const DeviceInfo& d = p.second;
            (d.isBLE ? ble : wifi)++;
            if (isWatched(d.mac)) watchedCount++;
            maxScore = std::max(maxScore, (int)d.score);
            devs.push_back(&d);
        }
        size_t n = std::min<size_t>(3, devs.size());
        std::partial_sort(devs.begin(), devs.begin() + n, devs.end(), [](const DeviceInfo* a, const DeviceInfo* b) {
            if (a->score != b->score) return a->score > b->score;
            return a->dwellSec() > b->dwellSec();
        });

        Level level = maxScore >= 75 ? Level::Alert
                    : (maxScore >= SCORE_WATCH || watchedCount > 0) ? Level::Watching
                    : Level::Clear;
        if (full) tileDrawn = false;
        drawTile(level, wifi, ble, watchedCount, maxScore);

        if (full) {
            tft.setTextColor(Col::MUTED, Col::BG);
            tft.drawString("HIGHEST SCORES", cardsX() + 2, headerY(), 2);
        }
        for (int i = 0; i < 3; i++) {
            const DeviceInfo* d = i < (int)n ? devs[i] : nullptr;
            topMacs[i] = d ? d->mac : String();
            drawCard(i, d);
        }
    }

    void drawTile(Level level, int wifi, int ble, int watchedCount, int maxScore) {
        Rect t = tileRect();
        uint16_t bg = level == Level::Alert ? Col::ALERT : level == Level::Watching ? Col::WARN : Col::OK;
        const char* word = level == Level::Alert ? "ALERT" : level == Level::Watching ? "WATCHING" : "ALL CLEAR";
        if (!tileDrawn || level != shownLevel) {
            tft.fillRoundRect(t.x, t.y, t.w, t.h, 8, bg);
            tileDrawn = true;
            shownLevel = level;
        }
        int cx = t.x + t.w / 2;
        String counts = String("WiFi ") + wifi + "   BLE " + ble;
        String watching = watchedCount ? String("Watching ") + watchedCount : String("Nothing watched");
        String where = currentZone >= 0 ? String("At ") + zones[currentZone].name + ": alerts paused"
                     : !goodFix() ? String("Weak GPS: places paused") : String("Tap for all devices");
        tft.setTextDatum(TC_DATUM);
        tft.setTextColor(TFT_BLACK, bg);
        tft.setTextPadding(t.w - 12);
        if (portrait()) {
            tft.drawString(word, cx, t.y + 6, 4);
            tft.drawString(counts, cx, t.y + 36, 2);
            tft.drawString(currentZone >= 0 || !goodFix() ? where : watching + "   Top " + maxScore, cx, t.y + 56, 2);
        } else {
            tft.drawString(word, cx, t.y + 16, 4);
            tft.drawString(counts, cx, t.y + 64, 2);
            tft.drawString(watching, cx, t.y + 86, 2);
            tft.drawString(String("Top score ") + maxScore, cx, t.y + 108, 2);
            tft.drawString(where, cx, t.y + 146, 1);
        }
        tft.setTextPadding(0);
        tft.setTextDatum(TL_DATUM);
    }

    void drawCard(int i, const DeviceInfo* d) {
        Rect r = cardRect(i);
        strip.fillSprite(Col::BG);
        strip.fillRoundRect(0, 0, r.w, r.h, 6, Col::PANEL);
        if (!d) {
            strip.setTextColor(Col::MUTED, Col::PANEL);
            strip.drawString("-", 10, 16, 2);
        } else {
            if (isWatched(d->mac)) strip.fillRect(0, 6, 3, r.h - 12, Col::WARN);
            strip.setTextColor(isFlaggedDevice(*d) ? Col::ALERT : Col::TEXT, Col::PANEL);
            strip.drawString(fitText(strip, d->name, r.w - 52, 2), 8, 4, 2);
            drawScoreBadge(strip, r.w - 22, 13, d->score);

            char dwell[12];
            fmtDwell(d->dwellSec(), dwell, sizeof(dwell));
            char line[40];
            snprintf(line, sizeof(line), "%s %ddBm  %dpl  %s", d->isBLE ? "BLE" : "WiFi", d->rssi, d->places, dwell);
            strip.setTextColor(Col::MUTED, Col::PANEL);
            strip.drawString(line, 8, 23, 1);
            const Signature* s = signatureById(d->sig);
            if (s) {
                strip.setTextColor(Col::WARN, Col::PANEL);
                strip.drawString(fitText(strip, s->label, r.w - 16, 1), 8, 35, 1);
            }
        }
        strip.pushSprite(r.x, r.y, 0, 0, r.w, r.h);
    }

    void touch(int x, int y) override {
        if (tileRect().hit(x, y)) { uiShow(devicesScreen); return; }
        for (int i = 0; i < 3; i++) {
            if (cardRect(i).hit(x, y) && topMacs[i].length()) { uiShowDetail(topMacs[i]); return; }
        }
    }
};

HomeScreen instance;
}  // namespace

Screen& homeScreen = instance;

// Settings: 3 x 3 grid of -/+ controls, plus Clear log (tap twice).
#include "ui_core.h"
#include "ui_screens.h"
#include "config.h"
#include "storage.h"
#include "tracker.h"
#include <SixCell.h>

namespace {

enum class Item { CellLevel, FollowPlaces, DwellMin, Brightness, BleInterval, ChannelHop, MaxDevices, Flip, ClearLog };
const Item ITEMS[9] = {Item::CellLevel, Item::FollowPlaces, Item::DwellMin,
                       Item::Brightness, Item::BleInterval, Item::ChannelHop,
                       Item::MaxDevices, Item::Flip, Item::ClearLog};
const int CELL_W = 106, CELL_H = 60;

Rect cellRect(int i) { return {(int16_t)((i % 3) * CELL_W + (i % 3 == 2 ? 1 : 0)), (int16_t)(CONTENT_Y + (i / 3) * CELL_H), CELL_W, CELL_H}; }
Rect minusRect(const Rect& c) { return {c.x, (int16_t)(c.y + 18), 34, 40}; }
Rect plusRect(const Rect& c) { return {(int16_t)(c.x + c.w - 34), (int16_t)(c.y + 18), 34, 40}; }

struct Spec { const char* label; int* value; int min, max, step; };

Spec spec(Item it) {
    switch (it) {
        case Item::CellLevel:    return {"Cell size",      &cfg.cellLevel, CELL_LEVEL_MIN, CELL_LEVEL_MAX, 1};
        case Item::FollowPlaces: return {"Alert places",   &cfg.followGrids, 2, 20, 1};
        case Item::DwellMin:     return {"Tracker min",    &cfg.dwellAlertMin, 2, 60, 1};
        case Item::Brightness:   return {"Brightness %",   &cfg.brightness, 10, 100, 10};
        case Item::BleInterval:  return {"BLE every s",    &cfg.bleScanInterval, 2, 30, 1};
        case Item::ChannelHop:   return {"WiFi hop ms",    &cfg.channelHopMs, 100, 5000, 100};
        case Item::MaxDevices:   return {"Max devices",    &cfg.maxDevices, 50, 500, 50};
        case Item::Flip:         return {"Flip screen",    &cfg.flipScreen, 0, 1, 1};
        default:                 return {"Log file",       nullptr, 0, 0, 0};
    }
}

struct SettingsScreen : Screen {
    unsigned long clearArmedUntil = 0;

    int tab() const override { return 3; }

    String valueText(Item it) {
        Spec s = spec(it);
        switch (it) {
            case Item::CellLevel: {
                float m = sixcell_cell_size_m(cfg.cellLevel);
                return m >= 1000 ? String(m / 1000, 1) + "km" : String((int)(m + 0.5f)) + "m";
            }
            case Item::Flip: return cfg.flipScreen ? "On" : "Off";
            default: return String(*s.value);
        }
    }

    void drawCell(int i) {
        Item it = ITEMS[i];
        Rect c = cellRect(i);
        Spec s = spec(it);
        tft.fillRect(c.x + 1, c.y + 1, c.w - 2, c.h - 2, Col::PANEL);
        tft.setTextColor(Col::MUTED, Col::PANEL);
        tft.setTextDatum(TC_DATUM);
        tft.drawString(s.label, c.x + c.w / 2, c.y + 4, 2);
        if (it == Item::ClearLog) {
            bool armed = millis() < clearArmedUntil;
            drawButton(tft, {c.x, (int16_t)(c.y + 18), c.w, 40}, armed ? "Tap again" : "Clear",
                       armed ? Col::ALERT : Col::PANEL2, armed ? TFT_BLACK : Col::TEXT, 2);
        } else {
            drawButton(tft, minusRect(c), "-", Col::PANEL2, Col::TEXT, 4);
            drawButton(tft, plusRect(c), "+", Col::PANEL2, Col::TEXT, 4);
            tft.setTextColor(Col::TEXT, Col::PANEL);
            tft.setTextDatum(MC_DATUM);
            tft.drawString(valueText(it), c.x + c.w / 2, c.y + 38, 2);
        }
        tft.setTextDatum(TL_DATUM);
    }

    void draw(bool full) override {
        if (full) {
            for (int i = 0; i < 9; i++) drawCell(i);
        } else if (clearArmedUntil && millis() >= clearArmedUntil) {
            clearArmedUntil = 0;
            drawCell(8);
        }
    }

    void change(Item it, int dir) {
        Spec s = spec(it);
        int v = *s.value;
        if (it == Item::Flip) v = v ? 0 : 1;
        else v = constrain(v + dir * s.step, s.min, s.max);
        if (v == *s.value) return;
        *s.value = v;
        saveConfig();
        if (it == Item::CellLevel) resetPlaces();
        if (it == Item::Brightness) uiApplyBrightness();
        if (it == Item::Flip) { uiApplyRotation(); return; }
    }

    void touch(int x, int y) override {
        for (int i = 0; i < 9; i++) {
            Rect c = cellRect(i);
            if (!c.hit(x, y)) continue;
            Item it = ITEMS[i];
            if (it == Item::ClearLog) {
                if (millis() < clearArmedUntil) {
                    clearLog();
                    clearLoggedCells();
                    clearArmedUntil = 0;
                } else {
                    clearArmedUntil = millis() + 3000;
                }
            } else if (minusRect(c).hit(x, y)) {
                change(it, -1);
            } else if (plusRect(c).hit(x, y)) {
                change(it, +1);
            } else {
                return;
            }
            drawCell(i);
            return;
        }
    }
};

SettingsScreen instance;
}  // namespace

Screen& settingsScreen = instance;

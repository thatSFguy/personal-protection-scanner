// Settings: grid of -/+ controls and toggles (3 x 4 landscape, 2 x 6 portrait), plus Clear log (tap twice).
#include "buzzer.h"
#include "ui_core.h"
#include "ui_screens.h"
#include "config.h"
#include "storage.h"
#include "tracker.h"

namespace {

enum class Item { PlaceSpacing, FollowPlaces, DwellMin, Brightness, ScreenTimeout, Buzzer, Cameras, BleInterval, ChannelHop, Touch, Orientation, ClearLog };
const int ITEM_COUNT = 12;
const Item ITEMS[ITEM_COUNT] = {Item::PlaceSpacing, Item::FollowPlaces, Item::DwellMin,
                                Item::Brightness, Item::ScreenTimeout, Item::Buzzer,
                                Item::Cameras, Item::BleInterval, Item::ChannelHop,
                                Item::Touch, Item::Orientation, Item::ClearLog};
const char* BUZZER_LEVELS[3] = {"Off", "Low", "High"};
const char* ORIENTATIONS[4] = {"Portrait", "Landscape", "Portrait 180", "Landsc. 180"};

// Items drawn as one button that acts on a tap instead of -/+
bool singleButton(Item it) {
    return it == Item::ClearLog || it == Item::Orientation || it == Item::Touch || it == Item::ScreenTimeout ||
           it == Item::Buzzer || it == Item::Cameras;
}

int cols() { return portrait() ? 2 : 3; }
Rect cellRect(int i) {
    int c = cols(), rows = (ITEM_COUNT + c - 1) / c;
    int w = SCREEN_W / c, h = CONTENT_H / rows;
    return {(int16_t)((i % c) * w), (int16_t)(CONTENT_Y + (i / c) * h), (int16_t)w, (int16_t)h};
}
Rect controlRect(const Rect& c) { return {c.x, (int16_t)(c.y + 18), c.w, (int16_t)(c.h - 20)}; }
Rect minusRect(const Rect& c) { Rect r = controlRect(c); r.w = 34; return r; }
Rect plusRect(const Rect& c) { Rect r = controlRect(c); r.x = c.x + c.w - 34; r.w = 34; return r; }

struct Spec { const char* label; int* value; int min, max, step; };

Spec spec(Item it) {
    switch (it) {
        case Item::PlaceSpacing: return {"Place every m",  &cfg.placeSpacingM, 100, 1000, 50};
        case Item::FollowPlaces: return {"Alert places",   &cfg.followGrids, 2, 20, 1};
        case Item::DwellMin:     return {"Tracker min",    &cfg.dwellAlertMin, 2, 60, 1};
        case Item::Brightness:   return {"Brightness %",   &cfg.brightness, 10, 100, 10};
        case Item::ScreenTimeout: return {"Sleep after",   &cfg.screenTimeoutS, 0, 0, 0};
        case Item::Buzzer:       return {"Buzzer",         &cfg.buzzer, 0, 2, 1};
        case Item::Cameras:      return {"Camera alerts",  &cfg.surveillanceAlerts, 0, 1, 1};
        case Item::BleInterval:  return {"BLE every s",    &cfg.bleScanInterval, 2, 30, 1};
        case Item::ChannelHop:   return {"WiFi hop ms",    &cfg.channelHopMs, 100, 5000, 100};
        case Item::Touch:        return {"Touch",          nullptr, 0, 0, 0};
        case Item::Orientation:  return {"Screen",         &cfg.orientation, 0, 3, 1};
        default:                 return {"Log file",       nullptr, 0, 0, 0};
    }
}

struct SettingsScreen : Screen {
    unsigned long clearArmedUntil = 0;

    int tab() const override { return 3; }

    String valueText(Item it) {
        Spec s = spec(it);
        switch (it) {
            case Item::Orientation: return ORIENTATIONS[constrain(cfg.orientation, 0, 3)];
            case Item::Buzzer: return BUZZER_LEVELS[constrain(cfg.buzzer, 0, 2)];
            case Item::Cameras: return cfg.surveillanceAlerts ? "On" : "Off";
            case Item::ScreenTimeout: {
                int t = cfg.screenTimeoutS;
                if (t == 0) return "Never";
                return t < 60 ? String(t) + " s" : String(t / 60) + " min";
            }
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
            drawButton(tft, controlRect(c), armed ? "Tap again" : "Clear",
                       armed ? Col::ALERT : Col::PANEL2, armed ? TFT_BLACK : Col::TEXT, 2);
        } else if (it == Item::Touch) {
            drawButton(tft, controlRect(c), "Calibrate", Col::PANEL2, Col::TEXT, 2);
        } else if (it == Item::Orientation || it == Item::ScreenTimeout || it == Item::Buzzer || it == Item::Cameras) {
            drawButton(tft, controlRect(c), valueText(it).c_str(), Col::PANEL2, Col::TEXT, 2);
        } else {
            drawButton(tft, minusRect(c), "-", Col::PANEL2, Col::TEXT, 4);
            drawButton(tft, plusRect(c), "+", Col::PANEL2, Col::TEXT, 4);
            tft.setTextColor(Col::TEXT, Col::PANEL);
            tft.setTextDatum(MC_DATUM);
            Rect v = controlRect(c);
            int avail = c.w - 72;
            String text = valueText(it);
            uint8_t font = tft.textWidth(text, 2) <= avail ? 2 : 1;
            tft.drawString(fitText(tft, text, avail, font), c.x + c.w / 2, v.y + v.h / 2, font);
        }
        tft.setTextDatum(TL_DATUM);
    }

    void draw(bool full) override {
        if (full) {
            for (int i = 0; i < ITEM_COUNT; i++) drawCell(i);
        } else if (clearArmedUntil && millis() >= clearArmedUntil) {
            clearArmedUntil = 0;
            drawCell(ITEM_COUNT - 1);
        }
    }

    void change(Item it, int dir) {
        Spec s = spec(it);
        int v = *s.value;
        if (it == Item::Orientation) v = (v + dir + 4) % 4;
        else if (it == Item::Buzzer) v = (v + dir + 3) % 3;
        else if (it == Item::Cameras) v = !v;
        else if (it == Item::ScreenTimeout) {
            int idx = 0;  // next choice after the current value (a hand-edited value snaps to the list)
            while (idx < SCREEN_TIMEOUT_COUNT && SCREEN_TIMEOUTS[idx] <= v) idx++;
            v = SCREEN_TIMEOUTS[idx % SCREEN_TIMEOUT_COUNT];
        }
        else v = constrain(v + dir * s.step, s.min, s.max);
        if (v == *s.value) return;
        *s.value = v;
        saveConfig();
        if (it == Item::Brightness) uiApplyBrightness();
        if (it == Item::Orientation) { uiApplyRotation(); return; }
    }

    void touch(int x, int y) override {
        for (int i = 0; i < ITEM_COUNT; i++) {
            Rect c = cellRect(i);
            if (!c.hit(x, y)) continue;
            Item it = ITEMS[i];
            if (it == Item::Orientation) {
                if (controlRect(c).hit(x, y)) {
                    change(it, +1);
                    if (!uiTouchCalibrated()) uiCalibrateTouch();
                }
                return;  // the whole screen redraws in the new orientation
            } else if (it == Item::Touch) {
                if (controlRect(c).hit(x, y)) uiCalibrateTouch();
                return;
            } else if (it == Item::ScreenTimeout) {
                if (!controlRect(c).hit(x, y)) return;
                change(it, +1);
            } else if (it == Item::Cameras) {
                if (!controlRect(c).hit(x, y)) return;
                change(it, +1);
            } else if (it == Item::Buzzer) {
                if (!controlRect(c).hit(x, y)) return;
                change(it, +1);
                buzzerTest();  // silent when switched to Off
            } else if (it == Item::ClearLog) {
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

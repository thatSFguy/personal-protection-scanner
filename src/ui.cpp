// Landscape UI (320 x 240): status bar, content screens, tab bar, alert overlay.
// Design: docs/ui-workflow.md
#include "ui.h"
#include "ui_core.h"
#include "ui_screens.h"
#include "alerts.h"
#include "config.h"
#include "position.h"
#include "scanner.h"
#include "storage.h"
#include "zones.h"

static const int TFT_BACKLIGHT = 21;
static const int BL_CHANNEL = 0;
static const int BOOT_BUTTON = 0;

// Touch calibration per TFT rotation, from the v0.5 portrait calibration (rotation 0).
// Flags: 1 = swap axes, 2 = invert x, 4 = invert y. Rotation 1 swaps the axes (MADCTL MV);
// rotations 2 and 3 are 0 and 1 turned 180 degrees, so both axes invert relative to those.
static uint16_t touchCal[4][5] = {
    {339, 3470, 237, 3438, 2},          // 0 portrait (v0.5 calibration)
    {237, 3438, 339, 3470, 1},          // 1 landscape
    {339, 3470, 237, 3438, 4},          // 2 portrait 180
    {237, 3438, 339, 3470, 1 | 2 | 4},  // 3 landscape 180
};

static Screen* current = nullptr;
static Screen* detailReturn = nullptr;
static bool fullPending = true;
static bool dataDirty = true;
static bool showingAlert = false;
static bool screenOn = true;
static unsigned long lastLive = 0;
static unsigned long lastStatus = 0;
static int splashY = 0;

String detailMac;

static const char* TAB_LABELS[4] = {"HOME", "DEVICES", "LISTS", "SETTINGS"};
static const char* TAB_LABELS_NARROW[4] = {"HOME", "DEVICES", "LISTS", "SETUP"};

void uiRequestRedraw() { dataDirty = true; }
void uiInvalidate() { fullPending = true; }

void uiShow(Screen& s) {
    current = &s;
    fullPending = true;
}

void uiShowDetail(const String& mac) {
    detailMac = mac;
    if (current != &detailScreen) detailReturn = current;
    uiShow(detailScreen);
}

void uiBack() {
    uiShow(detailReturn ? *detailReturn : homeScreen);
}

void uiApplyBrightness() {
    ledcWrite(BL_CHANNEL, screenOn ? cfg.brightness * 255 / 100 : 0);
}

void uiApplyRotation() {
    int r = constrain(cfg.orientation, 0, 3);
    tft.setRotation(r);
    tft.setTouch(touchCal[r]);
    SCREEN_W = tft.width();
    SCREEN_H = tft.height();
    CONTENT_H = SCREEN_H - STATUS_H - TAB_H;
    TAB_Y = STATUS_H + CONTENT_H;
    tft.fillScreen(Col::BG);
    fullPending = true;
}

static void setScreenOn(bool on) {
    screenOn = on;
    uiApplyBrightness();
    if (on) fullPending = true;
}

void uiBegin() {
    ledcSetup(BL_CHANNEL, 5000, 8);
    ledcAttachPin(TFT_BACKLIGHT, BL_CHANNEL);
    pinMode(BOOT_BUTTON, INPUT_PULLUP);

    tft.init();
    uiApplyRotation();  // default orientation until the config is loaded
    ledcWrite(BL_CHANNEL, 255);

    strip.setColorDepth(8);
    strip.createSprite(SCREEN_W, 52);

    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(Col::TEXT, Col::BG);
    tft.drawString("Protection Scanner", SCREEN_W / 2, 40, 4);
    tft.setTextColor(Col::MUTED, Col::BG);
    tft.drawString(FW_VERSION, SCREEN_W / 2, 72, 2);
    tft.setTextDatum(TL_DATUM);
    splashY = 104;
}

void uiSplashLine(const char* msg) {
    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(Col::TEXT, Col::BG);
    tft.drawString(msg, SCREEN_W / 2, splashY, 2);
    tft.setTextDatum(TL_DATUM);
    splashY += 18;
}

void uiSplashDone() {
    // Settings are loaded now: apply them
    uiApplyRotation();
    uiApplyBrightness();
    Serial.printf("UI ready, free heap %d\n", ESP.getFreeHeap());
    current = &homeScreen;
    fullPending = true;
}

static void drawStatusBar() {
    strip.fillSprite(Col::PANEL);
    strip.setTextDatum(ML_DATUM);
    int cy = STATUS_H / 2;

    if (hasFix()) {
        // Amber when the fix is too weak to count places
        strip.setTextColor(goodFix() ? Col::OK : Col::WARN, Col::PANEL);
        strip.drawString(String("GPS ") + gps.satellites.value(), 4, cy, 2);
        // Safe place name, or the cell ID when there is room
        if (currentZone >= 0) {
            strip.setTextColor(Col::OK, Col::PANEL);
            strip.drawString(fitText(strip, zones[currentZone].name, SCREEN_W - 196, 2), 58, cy, 2);
        } else if (!portrait()) {
            strip.setTextColor(goodFix() ? Col::MUTED : Col::WARN, Col::PANEL);
            strip.drawString(currentCellText, 58, cy, 2);
        }
    } else {
        strip.setTextColor(Col::WARN, Col::PANEL);
        strip.drawString("NO GPS FIX", 4, cy, 2);
    }

    strip.setTextColor(bleScanning() ? Col::INFO : Col::MUTED, Col::PANEL);
    strip.drawString(bleScanning() ? "BLE" : (String("Ch") + currentChannel).c_str(), SCREEN_W - 134, cy, 2);

    bool sdOk = sdReady && storageLogOpen();
    strip.setTextColor(sdOk ? Col::OK : Col::ALERT, Col::PANEL);
    strip.drawString(sdOk ? "SD" : "NO SD", SCREEN_W - 92, cy, 2);

    char clock[12];
    if (gps.time.isValid() && gps.time.age() < 5000) {
        snprintf(clock, sizeof(clock), "%02d:%02dZ", gps.time.hour(), gps.time.minute());
    } else {
        unsigned long m = millis() / 60000;
        snprintf(clock, sizeof(clock), "up %lu:%02lu", m / 60, m % 60);
    }
    strip.setTextDatum(MR_DATUM);
    strip.setTextColor(Col::TEXT, Col::PANEL);
    strip.drawString(clock, SCREEN_W - 4, cy, 2);
    strip.setTextDatum(TL_DATUM);

    strip.pushSprite(0, 0, 0, 0, SCREEN_W, STATUS_H);
}

static void drawTabBar(int active) {
    int w = SCREEN_W / 4;
    for (int i = 0; i < 4; i++) {
        Rect r = {(int16_t)(i * w), (int16_t)TAB_Y, (int16_t)w, TAB_H};
        bool on = i == active;
        uint16_t bg = on ? Col::PANEL2 : Col::PANEL;
        tft.fillRect(r.x, r.y, r.w, r.h, bg);
        if (on) tft.fillRect(r.x + 8, r.y, r.w - 16, 3, Col::INFO);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(on ? Col::TEXT : Col::MUTED, bg);
        const char* label = portrait() ? TAB_LABELS_NARROW[i] : TAB_LABELS[i];
        uint8_t font = tft.textWidth(label, 2) <= w - 6 ? 2 : 1;
        tft.drawString(label, r.x + r.w / 2, r.y + r.h / 2 + 1, font);
        tft.setTextDatum(TL_DATUM);
    }
    tft.drawFastHLine(0, TAB_Y, SCREEN_W, Col::BG);
}

static Screen& tabScreen(int i) {
    switch (i) {
        case 1: return devicesScreen;
        case 2: return listsScreen;
        case 3: return settingsScreen;
        default: return homeScreen;
    }
}

static void handleTouch(int x, int y) {
    Serial.printf("Touch %d,%d\n", x, y);
    if (!screenOn) {
        setScreenOn(true);
        return;
    }
    if (showingAlert) {
        alertScreen.touch(x, y);
        return;
    }
    if (y >= TAB_Y && current->tab() >= 0) {
        Screen& s = tabScreen(min(3, x / (SCREEN_W / 4)));
        if (&s != current) uiShow(s);
        return;
    }
    current->touch(x, y);
}

static void pollTouch() {
    static bool down = false;
    static unsigned long releasedAt = 0;
    uint16_t x, y;
    bool pressed = tft.getTouch(&x, &y);
    if (pressed) {
        // New press only after a clean release of at least 80 ms
        if (!down && millis() - releasedAt > 80) handleTouch(x, y);
        down = true;
    } else if (down) {
        down = false;
        releasedAt = millis();
    }
}

static void pollBootButton() {
    static bool last = HIGH;
    static unsigned long changedAt = 0;
    bool now = digitalRead(BOOT_BUTTON);
    if (now != last && millis() - changedAt > 50) {
        changedAt = millis();
        last = now;
        if (now == LOW) setScreenOn(!screenOn);
    }
}

void uiUpdate() {
    pollBootButton();
    pollTouch();

    // Alert overlay
    bool haveAlert = currentAlert() != nullptr;
    if (haveAlert && !showingAlert) {
        showingAlert = true;
        fullPending = true;
        if (!screenOn) setScreenOn(true);
    } else if (!haveAlert && showingAlert) {
        showingAlert = false;
        fullPending = true;
    }

    if (!screenOn) return;
    unsigned long now = millis();

    if (showingAlert) {
        if (fullPending) {
            fullPending = false;
            alertScreen.draw(true);
        }
        return;
    }

    if (fullPending) {
        fullPending = false;
        dataDirty = false;
        lastLive = now;
        int tab = current->tab();
        if (tab >= 0) {
            clearContent();
            drawTabBar(tab);
        } else {
            tft.fillRect(0, CONTENT_Y, SCREEN_W, SCREEN_H - CONTENT_Y, Col::BG);
        }
        drawStatusBar();
        lastStatus = now;
        current->draw(true);
        return;
    }

    if (dataDirty && now - lastLive >= 1000) {
        dataDirty = false;
        lastLive = now;
        current->draw(false);
    }
    if (now - lastStatus >= 1000) {
        lastStatus = now;
        drawStatusBar();
    }
}

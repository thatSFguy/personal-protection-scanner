// OLED UI for the XIAO ESP32-S3 build: a 128 x 64 SH1106 on I2C and the BOOT button.
//   press: next page, or OK on an alert          hold 1.5 s on an alert: Ignore that device
//   hold 1.5 s on a page: Status = save a safe place here, Top = buzzer Off/Low/High,
//                         Surveillance = camera alerts on/off
// Pages: status, top devices, surveillance. Alerts take over the screen until answered.
#include "ui.h"
#include "alerts.h"
#include "buzzer.h"
#include "config.h"
#include "position.h"
#include "signatures.h"
#include "storage.h"
#include "tracker.h"
#include "zones.h"
#include <U8g2lib.h>
#include <Wire.h>
#include <algorithm>
#include <vector>

#ifndef OLED_SDA
#define OLED_SDA SDA
#endif
#ifndef OLED_SCL
#define OLED_SCL SCL
#endif
#ifndef UI_BUTTON
#define UI_BUTTON 0  // BOOT
#endif
#ifndef UI_BUTTON2
#define UI_BUTTON2 -1  // an external button to GND, works the same as BOOT (-1 = none)
#endif

#ifdef BUTTON_SCAN
// Finding an external button (build with PLATFORMIO_BUILD_FLAGS="-D BUTTON_SCAN"): free XIAO pins with pull-ups; any that goes low is printed
static const int SCAN_PINS[] = {1, 3, 4, 7, 8, 9};  // D0, D2, D3, D8, D9, D10
static void scanBegin() { for (int p : SCAN_PINS) pinMode(p, INPUT_PULLUP); }
static bool scanDown() {
    static int lastLow = -1;
    for (int p : SCAN_PINS) {
        if (digitalRead(p) == LOW) {
            if (lastLow != p) Serial.printf("BUTTON on GPIO%d\n", p);
            lastLow = p;
            return true;
        }
    }
    lastLow = -1;
    return false;
}
#endif

static U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, OLED_SCL, OLED_SDA);

static const int PAGES = 3;
static int page = 0;
static bool dirty = true;
static unsigned long lastDraw = 0, lastActivity = 0;
static bool asleep = false;

// A short message over the page after a hold action
static String toast;
static unsigned long toastUntil = 0;
static void showToast(const String& msg) { toast = msg; toastUntil = millis() + 2500; }

// Splash: boot progress, newest line at the bottom
static std::vector<String> splash;

static String fit(String s, int maxChars) {
    if ((int)s.length() <= maxChars) return s;
    return s.substring(0, maxChars - 1) + "~";
}

static String fmtBytes(size_t n) {
    if (n < 1024) return String(n) + " B";
    if (n < 1024 * 1024) return String(n / 1024) + " KB";
    return String(n / 1048576.0f, 1) + " MB";
}

static String fmtAgo(unsigned long ms) {
    unsigned long s = ms / 1000;
    if (s < 60) return String(s) + "s";
    if (s < 3600) return String(s / 60) + "m";
    return String(s / 3600) + "h";
}

// Bold title with a rule under it. No filled bar: on these small SH1106 panels a large lit area
// comes out striped (every other row dark), which makes inverted text hard to read.
static void header(const String& text, const String& right = "") {
    oled.setDrawColor(1);
    oled.setFont(u8g2_font_helvB08_tr);
    oled.drawStr(0, 9, text.c_str());
    if (right.length()) {
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawStr(128 - oled.getStrWidth(right.c_str()), 9, right.c_str());
    }
    oled.drawHLine(0, 11, 128);
}

static void line(int row, const String& text) {  // rows 0-4 under the header
    oled.setFont(u8g2_font_6x10_tr);
    oled.drawStr(0, 22 + row * 10, fit(text, 21).c_str());
}

// Wrap text into rows of 21 characters, at most maxRows
static int wrapped(int row, const String& text, int maxRows) {
    String rest = text;
    int used = 0;
    while (rest.length() && used < maxRows) {
        int cut = rest.length() <= 21 ? rest.length() : rest.lastIndexOf(' ', 21);
        if (cut <= 0) cut = min((int)rest.length(), 21);
        line(row + used++, rest.substring(0, cut));
        rest = rest.substring(cut);
        rest.trim();
    }
    return used;
}

static const char* gpsText() {
    static char buf[16];
    if (!hasFix()) return "No GPS";
    snprintf(buf, sizeof(buf), "GPS %d sat", (int)gps.satellites.value());
    return buf;
}

static void drawStatus() {
    int watch = 0, cams = 0;
    for (auto& p : latestDevices) {
        const Signature* s = signatureById(p.second.sig);
        if (s && s->surveillance) cams++;
        else if (p.second.score >= SCORE_WATCH) watch++;
    }
    header("Protection Scanner", String(page + 1) + "/" + PAGES);
    line(0, gpsText());
    line(1, currentZone >= 0 ? String("In ") + zones[currentZone].name : String(activePlace() ? "Counting places" : "Not counting places"));
    line(2, String(latestDevices.size()) + " devices, " + watch + " watch");
    line(3, String(cams) + " surveillance");
    if (!storageReady) line(4, String(storageName()) + " failed");
    else if (storageLogFull()) line(4, "LOG FULL: copy+clear");
    else line(4, String("Log ") + fmtBytes(storageLogSize()));
}

static void drawTop() {
    std::vector<const DeviceInfo*> list;
    for (auto& p : latestDevices) {
        const Signature* s = signatureById(p.second.sig);
        if (!(s && s->surveillance)) list.push_back(&p.second);
    }
    std::sort(list.begin(), list.end(), [](const DeviceInfo* a, const DeviceInfo* b) { return a->score > b->score; });
    header("Top devices", String(page + 1) + "/" + PAGES);
    if (list.empty()) { line(1, "Nothing heard yet"); return; }
    for (int i = 0; i < 5 && i < (int)list.size(); i++) {
        const DeviceInfo* d = list[i];
        char sc[5];
        snprintf(sc, sizeof(sc), "%3d", d->score);
        String name = d->name == d->mac ? d->mac.substring(9) : d->name;  // last 3 bytes for unnamed
        line(i, String(sc) + (isWatched(d->mac) ? "*" : " ") + name);
    }
}

static void drawSurveillance() {
    std::vector<const DeviceInfo*> list;
    for (auto& p : latestDevices) {
        const Signature* s = signatureById(p.second.sig);
        if (s && s->surveillance) list.push_back(&p.second);
    }
    std::sort(list.begin(), list.end(), [](const DeviceInfo* a, const DeviceInfo* b) { return a->lastSeen > b->lastSeen; });
    header("Surveillance", String(page + 1) + "/" + PAGES);
    if (list.empty()) {
        line(0, "None heard yet");
        line(2, cfg.surveillanceAlerts ? "Alerts on" : "Alerts off");
        return;
    }
    unsigned long now = millis();
    for (int i = 0; i < 5 && i < (int)list.size(); i++) {
        const DeviceInfo* d = list[i];
        String label = signatureById(d->sig)->label;
        label.replace("Flock Safety camera", "Flock camera");
        label.replace("Raven gunshot detector", "Raven");
        line(i, fit(label, 14) + " " + d->rssi + " " + fmtAgo(now - d->lastSeen));
    }
}

static void drawAlert(const AlertInfo& a) {
    const char* title = a.kind == AlertKind::Flagged ? "FLAGGED DEVICE"
                      : a.kind == AlertKind::Tracker ? "TRACKER NEARBY"
                      : a.kind == AlertKind::Surveillance ? "SURVEILLANCE"
                      : "FOLLOWING YOU?";
    int waiting = alertsWaiting();
    header(title, waiting ? String("+") + waiting : String(a.score));
    String name = a.name == a.mac ? a.mac : a.name;
    line(0, name);
    int used = wrapped(1, a.reason, 3);
    (void)used;
    oled.setFont(u8g2_font_5x8_tr);
    oled.drawStr(0, 63, "press: OK  hold: ignore");
}

static void draw() {
    oled.clearBuffer();
    if (const AlertInfo* a = currentAlert()) drawAlert(*a);
    else if (page == 0) drawStatus();
    else if (page == 1) drawTop();
    else drawSurveillance();
    if (!currentAlert() && millis() < toastUntil) {
        oled.setDrawColor(0); oled.drawBox(4, 24, 120, 22);
        oled.setDrawColor(1); oled.drawFrame(4, 24, 120, 22);
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawStr(64 - oled.getStrWidth(fit(toast, 19).c_str()) / 2, 38, fit(toast, 19).c_str());
    }
    oled.sendBuffer();
}

static void wake() {
    lastActivity = millis();
    if (asleep) { asleep = false; oled.setPowerSave(0); }
    dirty = true;
}

void uiBegin() {
    pinMode(UI_BUTTON, INPUT_PULLUP);
    if (UI_BUTTON2 >= 0) pinMode(UI_BUTTON2, INPUT_PULLUP);
#ifdef BUTTON_SCAN
    scanBegin();
#endif
    oled.begin();
    oled.setContrast(160);  // full contrast makes the panel's rows uneven
    uiSplashLine("Protection Scanner");
    uiSplashLine(FW_VERSION);
    lastActivity = millis();
}

void uiSplashLine(const char* msg) {
    splash.push_back(msg);
    if (splash.size() > 6) splash.erase(splash.begin());
    oled.clearBuffer();
    oled.setFont(u8g2_font_6x10_tr);
    for (size_t i = 0; i < splash.size(); i++) oled.drawStr(0, 10 + i * 10, fit(splash[i], 21).c_str());
    oled.sendBuffer();
}

void uiSplashDone() {
    splash.clear();
    dirty = true;
}

// Display tests, for telling a panel fault from a driver setting:
//   oled fill | oled even | oled odd   light everything / even rows / odd rows for 2 minutes
//   oled com <hex>                    send "COM pins" (0xDA) with this value, e.g. 02 or 12
//   oled normal                       back to the pages
static unsigned long testUntil = 0;
bool uiSerialCommand(const String& line) {
    if (!line.startsWith("oled ")) return false;
    String arg = line.substring(5);
    if (arg == "fill" || arg == "even" || arg == "odd") {
        oled.clearBuffer();
        for (int y = 0; y < 64; y++) {
            if (arg == "fill" || (arg == "even") == (y % 2 == 0)) oled.drawHLine(0, y, 128);
        }
        oled.sendBuffer();
        if (asleep) { asleep = false; oled.setPowerSave(0); }
        testUntil = millis() + 120000;
    } else if (arg.startsWith("com ")) {
        uint8_t v = (uint8_t)strtol(arg.substring(4).c_str(), nullptr, 16);
        oled.sendF("ca", 0xDA, v);
    } else if (arg == "normal") {
        testUntil = 0;
        dirty = true;
    } else {
        Serial.println("oled fill|even|odd|com <hex>|normal");
        return true;
    }
    Serial.printf("-----OLED %s-----\n", arg.c_str());
    return true;
}

void uiRequestRedraw() { dirty = true; }
void uiInvalidate() { dirty = true; }

static const char* BUZZER_NAMES[] = {"Off", "Low", "High"};
static void holdAction() {
    if (page == 0) {
        bool ok = addZoneHere();
        showToast(ok ? String("Saved: ") + zones.back().name : String("No GPS or WiFi here"));
    } else if (page == 1) {
        cfg.buzzer = (cfg.buzzer + 1) % 3;
        saveConfig();
        buzzerTest();
        showToast(String("Buzzer ") + BUZZER_NAMES[cfg.buzzer]);
    } else {
        cfg.surveillanceAlerts = !cfg.surveillanceAlerts;
        saveConfig();
        showToast(cfg.surveillanceAlerts ? "Camera alerts on" : "Camera alerts off");
    }
}

// BOOT button: short press and long press (1.5 s), debounced
static void button() {
    static bool wasDown = false, longDone = false;
    static unsigned long downAt = 0;
    bool down = digitalRead(UI_BUTTON) == LOW || (UI_BUTTON2 >= 0 && digitalRead(UI_BUTTON2) == LOW);
#ifdef BUTTON_SCAN
    down |= scanDown();
#endif
    unsigned long now = millis();
    if (down && !wasDown) { downAt = now; longDone = false; }
    if (down && !longDone && now - downAt >= 1500) {
        longDone = true;
        bool wasAsleep = asleep;
        wake();
        if (currentAlert()) alertWhitelist();
        else if (!wasAsleep) holdAction();
    }
    if (!down && wasDown && !longDone && now - downAt >= 30) {
        bool wasAsleep = asleep;
        wake();
        if (!wasAsleep) {
            if (currentAlert()) alertDismiss();
            else page = (page + 1) % PAGES;
        }
    }
    wasDown = down;
}

void uiUpdate() {
    button();
    unsigned long now = millis();
    static String lastAlert;
    const AlertInfo* a = currentAlert();
    String key = a ? a->mac + (int)a->kind : String();
    if (a && key != lastAlert) wake();  // a new alert lights the screen
    lastAlert = key;
    if (!asleep && cfg.screenTimeoutS > 0 && !a && now - lastActivity > (unsigned long)cfg.screenTimeoutS * 1000UL) {
        asleep = true;
        oled.setPowerSave(1);
    }
    if (asleep) return;
    if (testUntil && (long)(millis() - testUntil) < 0) return;  // a display test is showing
    testUntil = 0;
    // Live data (GPS, ages) changes all the time: redraw at least every 2 s, at most every 0.3 s
    if ((dirty && now - lastDraw >= 300) || now - lastDraw >= 2000 || (toastUntil && now >= toastUntil)) {
        if (now >= toastUntil) toastUntil = 0;
        dirty = false;
        lastDraw = now;
        draw();
    }
}

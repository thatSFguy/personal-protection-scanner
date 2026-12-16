// Legacy v0.5 screens (portrait), moved here unchanged while the new landscape UI is built.
#include "ui.h"
#include "alerts.h"
#include "config.h"
#include "lists.h"
#include "position.h"
#include "scanner.h"
#include "storage.h"
#include "tracker.h"
#include <TFT_eSPI.h>
#include <SixCell.h>
#include <algorithm>
#include <vector>

static const int TFT_BACKLIGHT = 21;

// Touch calibration data for CYD in portrait mode (rotation 0)
static uint16_t touchCalData[5] = {339, 3470, 237, 3438, 2};

static TFT_eSPI tft = TFT_eSPI();

// UI States
enum State { SCAN, WHITELIST, FLAG, CONFIG };
static State currentState = SCAN;

// Portrait layout: 240 x 320
struct Button {
    int x, y, w, h;
    const char* label;
};
static Button navBtns[4] = {
    {0,   280, 60, 40, "WhtLst"},
    {60,  280, 60, 40, "Flag"},
    {120, 280, 60, 40, "Scan"},
    {180, 280, 60, 40, "Cfg"}
};
static Button scrollUp   = {200, 30, 40, 40, "UP"};
static Button scrollDown = {200, 230, 40, 40, "DN"};

// Scroll & redraw
static int scrollOffset = 0;
static bool needsRedraw = true;
static bool needsFullClear = true;
static int flagScrollOffset = 0;
static bool alertScreenDrawn = false;  // avoid redrawing every loop

static void drawScan();
static void doWhitelist();
static void doFlag();
static void doConfig();
static void handleWhitelistTouch(uint16_t x, uint16_t y);
static void handleFlagTouch(uint16_t x, uint16_t y);
static void handleConfigTouch(uint16_t x, uint16_t y);
static void drawNavButtons();
static void drawScrollButtons();

static bool inRect(uint16_t tx, uint16_t ty, Button& b) {
    return tx >= b.x && tx <= b.x + b.w && ty >= b.y && ty <= b.y + b.h;
}

void uiRequestRedraw() {
    needsRedraw = true;
}

void uiBegin() {
    pinMode(TFT_BACKLIGHT, OUTPUT);
    digitalWrite(TFT_BACKLIGHT, HIGH);

    tft.init();
    tft.setRotation(0);
    tft.fillScreen(TFT_BLACK);
    tft.setTouch(touchCalData);

    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(2);
    tft.println("Protection Scanner");
    tft.setTextSize(1);
    tft.println(FW_VERSION);
    tft.setTextSize(2);
    tft.println("Initializing...");
}

void uiSplashLine(const char* msg) {
    tft.println(msg);
}

void uiSplashDone() {
    tft.println("Ready");
    delay(1000);
    tft.fillScreen(TFT_BLACK);
    needsFullClear = true;
    needsRedraw = true;
}

static void closeAlertScreen() {
    alertScreenDrawn = false;
    needsFullClear = true;
    needsRedraw = true;
}

static void handleTouch(uint16_t x, uint16_t y) {
    // Handle alert screen buttons first
    if (alertActive) {
        // Monitor button: 10,200 100x50
        if (x >= 10 && x <= 110 && y >= 200 && y <= 250) {
            alertMonitorCurrent();
            closeAlertScreen();
            return;
        }
        // Whitelist/Ignore button: 130,200 100x50
        if (x >= 130 && x <= 230 && y >= 200 && y <= 250) {
            alertWhitelistCurrent();
            closeAlertScreen();
            return;
        }
        return;  // ignore other touches while alert is showing
    }
    for (int i = 0; i < 4; ++i) {
        if (inRect(x, y, navBtns[i])) {
            // Map: 0=WHITELIST, 1=FLAG, 2=SCAN, 3=CONFIG
            State newState;
            if (i == 0) newState = WHITELIST;
            else if (i == 1) newState = FLAG;
            else if (i == 2) newState = SCAN;
            else newState = CONFIG;
            if (newState != currentState) {
                currentState = newState;
                scrollOffset = 0;
                flagScrollOffset = 0;
                needsFullClear = true;
                needsRedraw = true;
            }
            return;
        }
    }
    if (currentState == SCAN) {
        if (inRect(x, y, scrollUp)) { if (scrollOffset > 0) { scrollOffset--; needsRedraw = true; } return; }
        if (inRect(x, y, scrollDown)) { scrollOffset++; needsRedraw = true; return; }
    }
    if (currentState == FLAG) {
        if (inRect(x, y, scrollUp)) { if (flagScrollOffset > 0) { flagScrollOffset--; needsRedraw = true; } return; }
        if (inRect(x, y, scrollDown)) { flagScrollOffset++; needsRedraw = true; return; }
    }
    if (currentState == WHITELIST) handleWhitelistTouch(x, y);
    else if (currentState == FLAG) handleFlagTouch(x, y);
    else if (currentState == CONFIG) handleConfigTouch(x, y);
}

static void drawAlertScreen() {
    AlertKind kind = pendingAlert;
    pendingAlert = AlertKind::None;
    bool isFlagged = kind == AlertKind::Flagged;

    uint16_t bgColor = isFlagged ? TFT_RED : TFT_ORANGE;
    uint16_t textColor = isFlagged ? TFT_WHITE : TFT_BLACK;
    tft.fillScreen(bgColor);

    tft.setCursor(10, 20);
    tft.setTextSize(3);
    tft.setTextColor(textColor);
    tft.println(isFlagged ? "FLAGGED!" : kind == AlertKind::Tracker ? "TRACKER?" : "FOLLOWING?");

    tft.setTextSize(2);
    tft.setCursor(10, 60);
    tft.printf("[%s]\n", alertIsBLE ? "BLE" : "WiFi");

    tft.setTextSize(1);
    tft.setCursor(10, 90);
    tft.printf("MAC: %s\n", alertMac.c_str());
    tft.printf("Name: %s\n", alertName.c_str());
    if (isFlagged) {
        tft.printf("Match: %s\n", alertReason.c_str());
    } else {
        tft.printf("%s\n", alertReason.c_str());
    }

    // Draw Monitor button (left half)
    tft.fillRect(10, 200, 100, 50, TFT_BLUE);
    tft.drawRect(10, 200, 100, 50, TFT_WHITE);
    tft.setTextSize(2);
    tft.setTextColor(TFT_WHITE);
    tft.setCursor(20, 215);
    tft.print("Monitor");

    // Draw Whitelist button (right half)
    tft.fillRect(130, 200, 100, 50, TFT_GREEN);
    tft.drawRect(130, 200, 100, 50, TFT_BLACK);
    tft.setTextSize(2);
    tft.setTextColor(TFT_BLACK);
    tft.setCursor(132, 215);
    tft.print("Ignore");
}

void uiUpdate() {
    uint16_t touchX, touchY;
    if (tft.getTouch(&touchX, &touchY)) {
        handleTouch(touchX, touchY);
        delay(300);
    }

    // Enter the persistent alert screen when a check raised an alert
    if (pendingAlert != AlertKind::None && !alertActive) {
        alertActive = true;
        alertScreenDrawn = false;
    }

    if (alertActive) {
        if (!alertScreenDrawn) {
            alertScreenDrawn = true;
            drawAlertScreen();
        }
        return;  // don't draw normal UI while alert is active
    }

    switch (currentState) {
        case SCAN:      drawScan(); break;
        case WHITELIST: doWhitelist(); break;
        case FLAG:      doFlag(); break;
        case CONFIG:    doConfig(); break;
    }
}

// --- Drawing ---
static void drawNavButtons() {
    for (int i = 0; i < 4; ++i) {
        Button& btn = navBtns[i];
        State btnState = (i == 0) ? WHITELIST : (i == 1) ? FLAG : (i == 2) ? SCAN : CONFIG;
        bool active = (currentState == btnState);
        uint16_t bg = active ? TFT_DARKGREY : TFT_BLACK;
        uint16_t fg = active ? TFT_GREEN : TFT_WHITE;
        tft.fillRect(btn.x, btn.y, btn.w, btn.h, bg);
        tft.drawRect(btn.x, btn.y, btn.w, btn.h, fg);
        tft.setTextColor(fg);
        tft.setTextSize(1);
        int textW = strlen(btn.label) * 6;
        tft.setCursor(btn.x + (btn.w - textW) / 2, btn.y + 16);
        tft.print(btn.label);
    }
}

static void drawScrollButtons() {
    tft.fillRect(scrollUp.x, scrollUp.y, scrollUp.w, scrollUp.h, TFT_DARKGREY);
    tft.drawRect(scrollUp.x, scrollUp.y, scrollUp.w, scrollUp.h, TFT_WHITE);
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(2);
    tft.setCursor(scrollUp.x + 8, scrollUp.y + 10);
    tft.print("^");

    tft.fillRect(scrollDown.x, scrollDown.y, scrollDown.w, scrollDown.h, TFT_DARKGREY);
    tft.drawRect(scrollDown.x, scrollDown.y, scrollDown.w, scrollDown.h, TFT_WHITE);
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(2);
    tft.setCursor(scrollDown.x + 8, scrollDown.y + 10);
    tft.print("v");
}

static void drawScan() {
    if (!needsRedraw) return;
    needsRedraw = false;

    if (needsFullClear) {
        needsFullClear = false;
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, 5);
        tft.print("Scanner");
        tft.setTextSize(1);
        tft.setCursor(160, 10);
        tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
        tft.print(FW_VERSION);
        drawNavButtons();
        drawScrollButtons();
    }

    // Sort by RSSI using pointers
    std::vector<DeviceInfo*> sorted;
    sorted.reserve(latestDevices.size());
    for (auto& pair : latestDevices) {
        sorted.push_back(&pair.second);
    }
    std::sort(sorted.begin(), sorted.end(), [](const DeviceInfo* a, const DeviceInfo* b) {
        return a->rssi > b->rssi;
    });

    int maxItems = 17;
    int maxScroll = (int)sorted.size() - maxItems;
    if (maxScroll < 0) maxScroll = 0;
    if (scrollOffset > maxScroll) scrollOffset = maxScroll;

    int cy = 30;
    tft.setTextSize(1);

    // Status line
    char phaseStr[16] = "";
    if (bleScanning()) snprintf(phaseStr, sizeof(phaseStr), "[BLE]");
    else snprintf(phaseStr, sizeof(phaseStr), "[Ch%2d]", currentChannel);

    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.printf("GPS:%-5s Tot:%-3d%s", gps.location.isValid() ? "OK" : "NoFix", (int)latestDevices.size(), phaseStr);
    int px = tft.getCursorX();
    if (px < 196) tft.fillRect(px, cy, 196 - px, 8, TFT_BLACK);
    cy += 10;

    // Cell + coords line
    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.setCursor(0, cy);
    if (currentCellText[0]) {
        tft.printf("C:%s        ", currentCellText);
    } else {
        double lat = gps.location.isValid() ? gps.location.lat() : 0.0;
        double lon = gps.location.isValid() ? gps.location.lng() : 0.0;
        tft.printf("%.4f,%.4f          ", lat, lon);
    }
    cy += 12;

    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.print("T Name             Ch RSSI");
    cy += 9;
    tft.drawLine(0, cy, 196, cy, TFT_DARKGREY);
    cy += 3;

    for (int i = scrollOffset; i < (int)sorted.size() && i < scrollOffset + maxItems; ++i) {
        DeviceInfo* dev = sorted[i];
        uint16_t color;
        if (dev->rssi > -50) color = TFT_GREEN;
        else if (dev->rssi > -70) color = TFT_YELLOW;
        else if (dev->rssi > -85) color = TFT_ORANGE;
        else color = TFT_RED;
        tft.setTextColor(color, TFT_BLACK);

        char typeChar = dev->isBLE ? 'B' : 'W';
        String dn = dev->name;
        if (dn.length() > 16) dn = dn.substring(0, 16);
        char chBuf[4] = "  ";
        if (!dev->isBLE) snprintf(chBuf, sizeof(chBuf), "%2d", dev->channel);

        tft.setCursor(0, cy);
        tft.printf("%c %-16s %s %4d", typeChar, dn.c_str(), chBuf, dev->rssi);
        cy += 13;
    }
    if (cy < 268) tft.fillRect(0, cy, 196, 268 - cy, TFT_BLACK);

    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.setCursor(0, 270);
    if ((int)sorted.size() > maxItems) {
        tft.printf("%d-%d of %d   ", scrollOffset + 1,
                   min(scrollOffset + maxItems, (int)sorted.size()),
                   (int)sorted.size());
    } else {
        tft.printf("%d devices   ", (int)sorted.size());
    }
}

static void doWhitelist() {
    if (!needsRedraw) return;
    needsRedraw = false;

    if (needsFullClear) {
        needsFullClear = false;
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, 5);
        tft.print("Whitelist");
        drawNavButtons();
    }

    int cy = 30;
    tft.setTextSize(1);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.println("Touch device to toggle          ");
    cy += 10;
    tft.drawLine(0, cy, 240, cy, TFT_DARKGREY);
    cy += 4;

    for (auto& pair : latestDevices) {
        if (cy > 268) break;
        String mac = pair.first;
        bool isOwn = ownDevices.find(mac) != ownDevices.end();
        tft.setTextColor(isOwn ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
        tft.setCursor(0, cy);
        String dn = pair.second.name;
        if (dn.length() > 22) dn = dn.substring(0, 22);
        tft.printf("%s %-22s   ", isOwn ? "[X]" : "[ ]", dn.c_str());
        cy += 14;
    }
    if (cy < 268) tft.fillRect(0, cy, 240, 268 - cy, TFT_BLACK);
}

static void doFlag() {
    if (!needsRedraw) return;
    needsRedraw = false;

    if (needsFullClear) {
        needsFullClear = false;
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, 5);
        tft.print("Flagged");
        drawNavButtons();
        drawScrollButtons();
    }

    std::vector<String> prefixes(flaggedPrefixes.begin(), flaggedPrefixes.end());

    int cy = 30;
    tft.setTextSize(1);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.printf("%d prefixes loaded           ", (int)prefixes.size());
    cy += 10;
    tft.drawLine(0, cy, 196, cy, TFT_DARKGREY);
    cy += 4;

    int maxItems = 22;
    int maxScroll = (int)prefixes.size() - maxItems;
    if (maxScroll < 0) maxScroll = 0;
    if (flagScrollOffset > maxScroll) flagScrollOffset = maxScroll;

    for (int i = flagScrollOffset; i < (int)prefixes.size() && i < flagScrollOffset + maxItems; ++i) {
        if (cy > 260) break;
        bool isMacPrefix = (prefixes[i].indexOf(':') >= 0);
        tft.setTextColor(isMacPrefix ? TFT_RED : TFT_YELLOW, TFT_BLACK);
        tft.setCursor(0, cy);
        String display = prefixes[i];
        if (display.length() > 30) display = display.substring(0, 30);
        tft.printf("%-32s", display.c_str());
        cy += 10;
    }
    if (cy < 268) tft.fillRect(0, cy, 196, 268 - cy, TFT_BLACK);

    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.setCursor(0, 270);
    if ((int)prefixes.size() > maxItems) {
        tft.printf("%d-%d of %d   ", flagScrollOffset + 1,
                   min(flagScrollOffset + maxItems, (int)prefixes.size()),
                   (int)prefixes.size());
    } else {
        tft.printf("%d entries   ", (int)prefixes.size());
    }
}

// --- Config screen ---
// Config items with labels, current values, min, max, step
struct ConfigItem {
    const char* label;
    int* value;
    int min;
    int max;
    int step;
    const char* unit;
};

static void doConfig() {
    if (!needsRedraw) return;
    needsRedraw = false;

    if (needsFullClear) {
        needsFullClear = false;
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, 5);
        tft.print("Config");
        tft.setTextSize(1);
        tft.setCursor(160, 10);
        tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
        tft.print(FW_VERSION);
        drawNavButtons();
    }

    ConfigItem items[] = {
        {"Cell Level",    &cfg.cellLevel,       CELL_LEVEL_MIN, CELL_LEVEL_MAX, 1, ""},
        {"Follow Places", &cfg.followGrids,      2,   20,  1, ""},
        {"Max Devices",   &cfg.maxDevices,       50,  500, 50, ""},
        {"Ch Hop",        &cfg.channelHopMs,    100, 5000, 100, "ms"},
        {"BLE Interval",  &cfg.bleScanInterval,   2,   30,  1, "s"},
    };
    int numItems = 5;

    int cy = 35;
    int rowH = 40;

    tft.setTextSize(1);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.print("          -   value   +");
    cy += 12;

    for (int i = 0; i < numItems; i++) {
        // Label
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(1);
        tft.setCursor(0, cy + 4);
        if (items[i].value == &cfg.cellLevel) {
            char cellLabel[16];
            snprintf(cellLabel, sizeof(cellLabel), "Cell ~%.0fm", sixcell_cell_size_m(cfg.cellLevel));
            tft.printf("%-14s", cellLabel);
        } else {
            tft.printf("%-14s", items[i].label);
        }

        // [-] button at x=90
        tft.fillRect(90, cy, 30, 24, TFT_DARKGREY);
        tft.drawRect(90, cy, 30, 24, TFT_WHITE);
        tft.setTextColor(TFT_WHITE);
        tft.setTextSize(2);
        tft.setCursor(100, cy + 4);
        tft.print("-");

        // Value
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setTextSize(2);
        char valBuf[16];
        snprintf(valBuf, sizeof(valBuf), "%d%s", *items[i].value, items[i].unit);
        // Center value in 60px space starting at x=125
        int valW = strlen(valBuf) * 12;
        int valX = 125 + (60 - valW) / 2;
        if (valX < 125) valX = 125;
        tft.setCursor(valX, cy + 4);
        // Clear value area first
        tft.fillRect(125, cy, 60, 24, TFT_BLACK);
        tft.setCursor(valX, cy + 4);
        tft.print(valBuf);

        // [+] button at x=190
        tft.fillRect(190, cy, 30, 24, TFT_DARKGREY);
        tft.drawRect(190, cy, 30, 24, TFT_WHITE);
        tft.setTextColor(TFT_WHITE);
        tft.setTextSize(2);
        tft.setCursor(198, cy + 4);
        tft.print("+");

        cy += rowH;
    }

    // Delete log button
    cy += 4;
    tft.fillRect(0, cy, 140, 22, TFT_MAROON);
    tft.drawRect(0, cy, 140, 22, TFT_RED);
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(1);
    tft.setCursor(8, cy + 7);
    tft.print("Delete devices.jsonl");

    // Free heap display
    cy += 28;
    tft.setTextSize(1);
    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.setCursor(0, cy);
    tft.printf("Heap: %dK  Dev: %d/%d     ", ESP.getFreeHeap() / 1024, (int)latestDevices.size(), cfg.maxDevices);
}

static void handleConfigTouch(uint16_t x, uint16_t y) {
    ConfigItem items[] = {
        {"Cell Level",    &cfg.cellLevel,       CELL_LEVEL_MIN, CELL_LEVEL_MAX, 1, ""},
        {"Follow Places", &cfg.followGrids,      2,   20,  1, ""},
        {"Max Devices",   &cfg.maxDevices,       50,  500, 50, ""},
        {"Ch Hop",        &cfg.channelHopMs,    100, 5000, 100, "ms"},
        {"BLE Interval",  &cfg.bleScanInterval,   2,   30,  1, "s"},
    };
    int numItems = 5;
    int startY = 47;
    int rowH = 40;

    for (int i = 0; i < numItems; i++) {
        int rowY = startY + i * rowH;
        if (y >= rowY && y < rowY + 24) {
            if (x >= 90 && x < 120) {
                *items[i].value -= items[i].step;
                if (*items[i].value < items[i].min) *items[i].value = items[i].min;
                saveConfig();
                needsRedraw = true;
                return;
            }
            if (x >= 190 && x < 220) {
                *items[i].value += items[i].step;
                if (*items[i].value > items[i].max) *items[i].value = items[i].max;
                saveConfig();
                needsRedraw = true;
                return;
            }
        }
    }

    // Delete log button area: starts at startY + numItems*rowH + 4, height 22
    int delBtnY = startY + numItems * rowH + 4;
    if (y >= delBtnY && y < delBtnY + 22 && x >= 0 && x < 140) {
        clearLog();
        clearLoggedCells();
        // Flash confirmation
        tft.fillRect(0, delBtnY, 200, 22, TFT_GREEN);
        tft.setTextColor(TFT_BLACK);
        tft.setTextSize(1);
        tft.setCursor(8, delBtnY + 7);
        tft.print("Deleted!");
        delay(800);
        needsFullClear = true;
        needsRedraw = true;
    }
}

static void handleWhitelistTouch(uint16_t x, uint16_t y) {
    int listY = y - 30 - 14;
    if (listY < 0) return;
    int index = listY / 14;
    int i = 0;
    for (auto& pair : latestDevices) {
        if (i == index) {
            String mac = pair.first;
            if (ownDevices.find(mac) != ownDevices.end()) ownDevices.erase(mac);
            else ownDevices.insert(mac);
            saveWhitelist();
            needsRedraw = true;
            return;
        }
        i++;
        if (i > 16) break;
    }
}

static void handleFlagTouch(uint16_t x, uint16_t y) {
    int listY = y - 44;
    if (listY < 0) return;
    int index = listY / 10 + flagScrollOffset;
    std::vector<String> prefixes(flaggedPrefixes.begin(), flaggedPrefixes.end());
    if (index >= 0 && index < (int)prefixes.size()) {
        flaggedPrefixes.erase(prefixes[index]);
        saveFlagged();
        needsRedraw = true;
    }
}

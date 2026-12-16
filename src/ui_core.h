#pragma once
// Shared drawing pieces for the landscape UI (320 x 240).
#include <Arduino.h>
#include <TFT_eSPI.h>

extern TFT_eSPI tft;
extern TFT_eSprite strip;   // 320 x 52, 8-bit: draw rows and cards off-screen, then push

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

namespace Col {
    constexpr uint16_t BG     = rgb(8, 10, 14);
    constexpr uint16_t PANEL  = rgb(28, 32, 40);
    constexpr uint16_t PANEL2 = rgb(52, 58, 72);
    constexpr uint16_t TEXT   = rgb(236, 238, 242);
    constexpr uint16_t MUTED  = rgb(140, 148, 160);
    constexpr uint16_t OK     = rgb(40, 190, 90);
    constexpr uint16_t WARN   = rgb(245, 170, 30);
    constexpr uint16_t ALERT  = rgb(230, 50, 50);
    constexpr uint16_t INFO   = rgb(60, 140, 230);
}

// Layout
constexpr int SCREEN_W = 320;
constexpr int SCREEN_H = 240;
constexpr int STATUS_H = 20;
constexpr int CONTENT_Y = STATUS_H;
constexpr int CONTENT_H = 180;
constexpr int TAB_Y = CONTENT_Y + CONTENT_H;  // 200
constexpr int TAB_H = SCREEN_H - TAB_Y;       // 40

struct Rect {
    int16_t x, y, w, h;
    bool hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// Score 0-100 -> green / amber / red
uint16_t scoreColor(uint8_t score);

// "45s", "12m", "1h05"
void fmtDwell(unsigned long sec, char* out, size_t n);

// Shorten text with ".." to fit maxW pixels in a font
String fitText(TFT_eSPI& g, const String& s, int maxW, uint8_t font);

// Rounded button with a centered label (draws on the screen or a sprite)
void drawButton(TFT_eSPI& g, const Rect& r, const char* label, uint16_t bg, uint16_t fg, uint8_t font = 2);

// Small rounded score badge, centered at (cx, cy)
void drawScoreBadge(TFT_eSPI& g, int cx, int cy, uint8_t score);

// Clear the content area
void clearContent();

// Up/down page buttons in the right column of the content area
extern const Rect PAGE_UP;
extern const Rect PAGE_DOWN;
void drawPageButtons(bool canUp, bool canDown);

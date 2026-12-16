#pragma once
// Shared drawing pieces for the UI. The layout follows the orientation setting:
// 240 x 320 in portrait, 320 x 240 in landscape.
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

// Layout: set by uiApplyRotation()
extern int SCREEN_W, SCREEN_H, CONTENT_H, TAB_Y;
constexpr int STATUS_H = 20;
constexpr int CONTENT_Y = STATUS_H;
constexpr int TAB_H = 40;
constexpr int ROW_H = 25;          // list row height
constexpr int MAX_ROWS = 10;
inline bool portrait() { return SCREEN_W < SCREEN_H; }
inline int listW() { return SCREEN_W - 42; }                     // list width, page buttons to the right
inline int listY() { return CONTENT_Y + 30; }                    // below a chip row
inline int listRows() { return min(MAX_ROWS, (CONTENT_H - 30) / ROW_H); }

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

// Word-wrap text into at most maxLines lines; returns the y below the last line
int drawWrapped(TFT_eSPI& g, const String& text, int x, int y, int maxW, uint8_t font, int lineH, int maxLines);

// Rounded button with a centered label; steps down to a smaller font if the label doesn't fit
void drawButton(TFT_eSPI& g, const Rect& r, const char* label, uint16_t bg, uint16_t fg, uint8_t font = 2);

// Small rounded score badge, centered at (cx, cy)
void drawScoreBadge(TFT_eSPI& g, int cx, int cy, uint8_t score);

// Clear the content area
void clearContent();

// Up/down page buttons in the right column of the content area
Rect pageUpRect();
Rect pageDownRect();
void drawPageButtons(bool canUp, bool canDown);

// Row of equal chips across the list width; chip i of n
Rect chipRect(int i, int n);

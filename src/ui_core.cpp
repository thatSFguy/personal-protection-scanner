#include "ui_core.h"
#include "tracker.h"

TFT_eSPI tft = TFT_eSPI();
TFT_eSprite strip = TFT_eSprite(&tft);

int SCREEN_W = 240, SCREEN_H = 320, CONTENT_H = 260, TAB_Y = 280;

uint16_t scoreColor(uint8_t score) {
    if (score >= 75) return Col::ALERT;
    if (score >= SCORE_WATCH) return Col::WARN;
    return Col::OK;
}

void fmtDwell(unsigned long sec, char* out, size_t n) {
    if (sec < 60) snprintf(out, n, "%lus", sec);
    else if (sec < 3600) snprintf(out, n, "%lum", sec / 60);
    else snprintf(out, n, "%luh%02lu", sec / 3600, (sec % 3600) / 60);
}

String fitText(TFT_eSPI& g, const String& s, int maxW, uint8_t font) {
    if (g.textWidth(s, font) <= maxW) return s;
    String t = s;
    while (t.length() > 1 && g.textWidth(t + "..", font) > maxW) t.remove(t.length() - 1);
    return t + "..";
}

int drawWrapped(TFT_eSPI& g, const String& text, int x, int y, int maxW, uint8_t font, int lineH, int maxLines) {
    String rest = text;
    for (int line = 0; line < maxLines && rest.length(); line++) {
        String part = rest;
        if (g.textWidth(part, font) > maxW && line < maxLines - 1) {
            // Break at the last space that fits
            int cut = -1;
            for (int i = 0; i < (int)rest.length(); i++) {
                if (rest[i] == ' ' && g.textWidth(rest.substring(0, i), font) <= maxW) cut = i;
            }
            if (cut > 0) part = rest.substring(0, cut);
        }
        g.drawString(fitText(g, part, maxW, font), x, y, font);
        rest = rest.substring(part.length());
        rest.trim();
        y += lineH;
    }
    return y;
}

void drawButton(TFT_eSPI& g, const Rect& r, const char* label, uint16_t bg, uint16_t fg, uint8_t font) {
    while (font > 1 && g.textWidth(label, font) > r.w - 10) font = font == 4 ? 2 : 1;
    g.fillRoundRect(r.x + 2, r.y + 2, r.w - 4, r.h - 4, 5, bg);
    g.setTextDatum(MC_DATUM);
    g.setTextColor(fg, bg);
    g.drawString(fitText(g, label, r.w - 10, font), r.x + r.w / 2, r.y + r.h / 2, font);
    g.setTextDatum(TL_DATUM);
}

void drawScoreBadge(TFT_eSPI& g, int cx, int cy, uint8_t score) {
    uint16_t c = scoreColor(score);
    g.fillRoundRect(cx - 16, cy - 9, 32, 18, 4, c);
    g.setTextDatum(MC_DATUM);
    g.setTextColor(TFT_BLACK, c);
    g.drawNumber(score, cx, cy + 1, 2);
    g.setTextDatum(TL_DATUM);
}

void clearContent() {
    tft.fillRect(0, CONTENT_Y, SCREEN_W, CONTENT_H, Col::BG);
}

Rect pageUpRect() {
    int h = (CONTENT_H - 34) / 2;
    return {(int16_t)(SCREEN_W - 40), (int16_t)(CONTENT_Y + 30), 40, (int16_t)h};
}

Rect pageDownRect() {
    Rect u = pageUpRect();
    return {u.x, (int16_t)(u.y + u.h + 4), u.w, u.h};
}

void drawPageButtons(bool canUp, bool canDown) {
    drawButton(tft, pageUpRect(), "^", canUp ? Col::PANEL2 : Col::PANEL, canUp ? Col::TEXT : Col::MUTED, 4);
    drawButton(tft, pageDownRect(), "v", canDown ? Col::PANEL2 : Col::PANEL, canDown ? Col::TEXT : Col::MUTED, 4);
}

Rect chipRect(int i, int n) {
    int w = (listW() - 2) / n;
    return {(int16_t)(2 + i * w), CONTENT_Y + 2, (int16_t)(w - 1), 26};
}

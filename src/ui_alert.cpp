// Alert: full screen over everything, with Dismiss / Watch / Whitelist.
#include "ui_core.h"
#include "ui_screens.h"
#include "alerts.h"

namespace {

Rect button(int i) {
    int w = SCREEN_W / 3;
    return {(int16_t)(i * w), (int16_t)(SCREEN_H - 56), (int16_t)(i == 2 ? SCREEN_W - 2 * w : w), 56};
}

struct AlertScreen : Screen {
    int tab() const override { return -1; }

    void draw(bool full) override {
        const AlertInfo* a = currentAlert();
        if (!a) return;
        bool amber = a->kind == AlertKind::Following;
        bool surv = a->kind == AlertKind::Surveillance;
        uint16_t head = surv ? Col::INFO : amber ? Col::WARN : Col::ALERT;
        const char* title = a->kind == AlertKind::Flagged ? "FLAGGED DEVICE"
                          : a->kind == AlertKind::Tracker ? "TRACKER NEARBY"
                          : surv ? "SURVEILLANCE NEARBY"
                          : "FOLLOWING YOU?";
        int textW = SCREEN_W - 20;

        tft.fillScreen(Col::BG);
        tft.fillRect(0, 0, SCREEN_W, 46, head);
        tft.setTextColor(TFT_BLACK, head);
        tft.drawString(fitText(tft, title, textW, 4), 10, 12, 4);

        tft.setTextColor(Col::TEXT, Col::BG);
        tft.drawString(fitText(tft, a->name, SCREEN_W - 70, 4), 10, 58, 4);
        drawScoreBadge(tft, SCREEN_W - 28, 70, a->score);
        tft.setTextColor(Col::MUTED, Col::BG);
        tft.drawString(String(a->isBLE ? "BLE  " : "WiFi  ") + a->mac, 10, 94, 2);
        tft.setTextColor(Col::TEXT, Col::BG);
        int y = drawWrapped(tft, a->reason, 10, 116, textW, 2, 18, 2);

        int waiting = alertsWaiting();
        if (waiting > 0) {
            tft.setTextColor(head, Col::BG);
            tft.drawString(String("+") + waiting + " more alert" + (waiting > 1 ? "s" : "") + " waiting", 10, y + 2, 2);
            y += 22;
        }
        // Help text only where it fits above the buttons
        int helpLines = portrait() ? 4 : 2;
        if (y + 4 + helpLines * 12 <= SCREEN_H - 58) {
            tft.setTextColor(Col::MUTED, Col::BG);
            if (surv) {
                y = drawWrapped(tft, "Fixed equipment, not following you. It alerts once per power-up.", 10, y + 4, textW, 1, 12, helpLines / 2);
                drawWrapped(tft, "Ignore: never alert for this one. Turn off in Settings.", 10, y, textW, 1, 12, helpLines / 2);
            } else {
                y = drawWrapped(tft, "Dismiss: alert again after more places.", 10, y + 4, textW, 1, 12, helpLines / 2);
                drawWrapped(tft, "Watch: keep it highlighted. Ignore: never alert.", 10, y, textW, 1, 12, helpLines / 2);
            }
        }

        drawButton(tft, button(0), "Dismiss", Col::PANEL2, Col::TEXT, 4);
        drawButton(tft, button(1), "Watch", Col::WARN, TFT_BLACK, 4);
        drawButton(tft, button(2), "Ignore", Col::OK, TFT_BLACK, 4);
    }

    void touch(int x, int y) override {
        if (button(0).hit(x, y)) alertDismiss();
        else if (button(1).hit(x, y)) alertWatch();
        else if (button(2).hit(x, y)) alertWhitelist();
        else return;
        uiInvalidate();  // next alert, or back to the screen underneath
    }
};

AlertScreen instance;
}  // namespace

Screen& alertScreen = instance;

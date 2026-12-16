// Alert: full screen over everything, with Dismiss / Watch / Whitelist.
#include "ui_core.h"
#include "ui_screens.h"
#include "alerts.h"

namespace {

const Rect BTN_DISMISS   = {0,   184, 106, 56};
const Rect BTN_WATCH     = {106, 184, 107, 56};
const Rect BTN_WHITELIST = {213, 184, 107, 56};

struct AlertScreen : Screen {
    int tab() const override { return -1; }

    void draw(bool full) override {
        const AlertInfo* a = currentAlert();
        if (!a) return;
        bool amber = a->kind == AlertKind::Following;
        uint16_t head = amber ? Col::WARN : Col::ALERT;
        const char* title = a->kind == AlertKind::Flagged ? "FLAGGED DEVICE"
                          : a->kind == AlertKind::Tracker ? "TRACKER NEARBY"
                          : "FOLLOWING YOU?";

        tft.fillScreen(Col::BG);
        tft.fillRect(0, 0, SCREEN_W, 46, head);
        tft.setTextColor(TFT_BLACK, head);
        tft.drawString(title, 10, 12, 4);
        int waiting = alertsWaiting();
        if (waiting > 0) {
            String more = String("+") + waiting + " MORE";
            int w = tft.textWidth(more, 2) + 14;
            tft.fillRoundRect(SCREEN_W - w - 6, 12, w, 22, 6, TFT_BLACK);
            tft.setTextColor(head, TFT_BLACK);
            tft.setTextDatum(MC_DATUM);
            tft.drawString(more, SCREEN_W - 6 - w / 2, 24, 2);
            tft.setTextDatum(TL_DATUM);
        }

        tft.setTextColor(Col::TEXT, Col::BG);
        tft.drawString(fitText(tft, a->name, 250, 4), 10, 58, 4);
        drawScoreBadge(tft, SCREEN_W - 28, 70, a->score);
        tft.setTextColor(Col::MUTED, Col::BG);
        tft.drawString(String(a->isBLE ? "BLE  " : "WiFi  ") + a->mac, 10, 94, 2);
        tft.setTextColor(Col::TEXT, Col::BG);
        tft.drawString(fitText(tft, a->reason, 300, 2), 10, 118, 2);
        tft.setTextColor(Col::MUTED, Col::BG);
        tft.drawString("Dismiss: alert again after more places", 10, 148, 1);
        tft.drawString("Watch: keep it highlighted   Whitelist: never alert", 10, 162, 1);

        drawButton(tft, BTN_DISMISS, "Dismiss", Col::PANEL2, Col::TEXT, 4);
        drawButton(tft, BTN_WATCH, "Watch", Col::WARN, TFT_BLACK, 4);
        drawButton(tft, BTN_WHITELIST, "Whitelist", Col::OK, TFT_BLACK, 2);
    }

    void touch(int x, int y) override {
        if (BTN_DISMISS.hit(x, y)) alertDismiss();
        else if (BTN_WATCH.hit(x, y)) alertWatch();
        else if (BTN_WHITELIST.hit(x, y)) alertWhitelist();
        else return;
        uiInvalidate();  // next alert, or back to the screen underneath
    }
};

AlertScreen instance;
}  // namespace

Screen& alertScreen = instance;

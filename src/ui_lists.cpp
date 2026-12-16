// Lists: whitelist and flag list, with remove and a 6-second undo.
#include "ui_core.h"
#include "ui_screens.h"
#include "lists.h"
#include <vector>

namespace {

const int ROWS = 6, ROW_H = 25, LIST_Y = CONTENT_Y + 30, LIST_W = 278;
const Rect CHIP_WL   = {2,   CONTENT_Y + 2, 137, 26};
const Rect CHIP_FLAG = {140, CONTENT_Y + 2, 137, 26};
const Rect UNDO_BTN  = {196, LIST_Y + 5 * ROW_H, 82, ROW_H};
const unsigned long UNDO_MS = 6000;

struct ListsScreen : Screen {
    bool flags = false;  // false = whitelist tab
    int page = 0;
    String rowItems[ROWS];
    String undoItem;
    bool undoIsFlag = false;
    unsigned long undoUntil = 0;

    int tab() const override { return 2; }

    std::set<String>& list() { return flags ? flaggedPrefixes : ownDevices; }

    void draw(bool full) override {
        bool undoShowing = undoItem.length() && millis() < undoUntil;
        if (!full) {
            // Only the undo strip changes on its own
            if (undoItem.length() && !undoShowing) { undoItem = ""; uiInvalidate(); }
            return;
        }
        drawButton(tft, CHIP_WL, (String("Whitelist ") + ownDevices.size()).c_str(),
                   flags ? Col::PANEL : Col::INFO, flags ? Col::TEXT : TFT_BLACK, 2);
        drawButton(tft, CHIP_FLAG, (String("Flags ") + flaggedPrefixes.size()).c_str(),
                   flags ? Col::INFO : Col::PANEL, flags ? TFT_BLACK : Col::TEXT, 2);

        std::vector<String> items(list().begin(), list().end());
        int pages = std::max(1, ((int)items.size() + ROWS - 1) / ROWS);
        if (page >= pages) page = pages - 1;
        drawPageButtons(page > 0, page < pages - 1);

        for (int r = 0; r < ROWS; r++) {
            int idx = page * ROWS + r;
            rowItems[r] = idx < (int)items.size() ? items[idx] : String();
            int y = LIST_Y + r * ROW_H;
            uint16_t bg = (r % 2) ? Col::BG : Col::PANEL;
            if (rowItems[r].length()) {
                tft.fillRect(0, y, LIST_W, ROW_H, bg);
                bool mac = rowItems[r].indexOf(':') >= 0;
                tft.setTextColor(flags ? (mac ? Col::ALERT : Col::WARN) : Col::TEXT, bg);
                tft.drawString(fitText(tft, rowItems[r], 220, 2), 8, y + 5, 2);
                drawButton(tft, {(int16_t)(LIST_W - 40), (int16_t)y, 40, ROW_H}, "X", Col::PANEL2, Col::TEXT, 2);
            } else if (r == 0) {
                tft.setTextColor(Col::MUTED, Col::BG);
                tft.drawString(flags ? "Flag list is empty" : "Nothing whitelisted yet", 8, y + 5, 2);
            }
        }

        if (undoShowing) {
            int y = LIST_Y + 5 * ROW_H;
            tft.fillRect(0, y, LIST_W, ROW_H, Col::PANEL2);
            tft.setTextColor(Col::TEXT, Col::PANEL2);
            tft.drawString(fitText(tft, String("Removed ") + undoItem, 180, 2), 8, y + 5, 2);
            drawButton(tft, UNDO_BTN, "UNDO", Col::INFO, TFT_BLACK, 2);
        }
    }

    void touch(int x, int y) override {
        if (CHIP_WL.hit(x, y) || CHIP_FLAG.hit(x, y)) {
            bool f = CHIP_FLAG.hit(x, y);
            if (f != flags) { flags = f; page = 0; uiInvalidate(); }
            return;
        }
        if (PAGE_UP.hit(x, y)) { if (page > 0) { page--; uiInvalidate(); } return; }
        if (PAGE_DOWN.hit(x, y)) { page++; uiInvalidate(); return; }

        if (undoItem.length() && millis() < undoUntil && UNDO_BTN.hit(x, y)) {
            (undoIsFlag ? flaggedPrefixes : ownDevices).insert(undoItem);
            undoIsFlag ? saveFlagged() : saveWhitelist();
            undoItem = "";
            uiInvalidate();
            return;
        }

        // Remove button at the right end of a row
        if (x >= LIST_W - 40 && x < LIST_W && y >= LIST_Y) {
            int r = (y - LIST_Y) / ROW_H;
            bool underUndo = undoItem.length() && millis() < undoUntil && r == ROWS - 1;
            if (r >= 0 && r < ROWS && rowItems[r].length() && !underUndo) {
                list().erase(rowItems[r]);
                flags ? saveFlagged() : saveWhitelist();
                undoItem = rowItems[r];
                undoIsFlag = flags;
                undoUntil = millis() + UNDO_MS;
                uiInvalidate();
            }
        }
    }
};

ListsScreen instance;
}  // namespace

Screen& listsScreen = instance;

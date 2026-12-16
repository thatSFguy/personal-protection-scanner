// Lists: whitelist and flag list, with remove and a 6-second undo.
#include "ui_core.h"
#include "ui_screens.h"
#include "lists.h"
#include <algorithm>
#include <set>
#include <vector>

namespace {

const unsigned long UNDO_MS = 6000;

Rect removeRect(int r) { return {(int16_t)(listW() - 40), (int16_t)(listY() + r * ROW_H), 40, ROW_H}; }
int undoRow() { return listRows() - 1; }
Rect undoButton() { return {(int16_t)(listW() - 82), (int16_t)(listY() + undoRow() * ROW_H), 82, ROW_H}; }

struct ListsScreen : Screen {
    bool flags = false;  // false = whitelist tab
    int page = 0;
    String rowItems[MAX_ROWS];
    String undoItem;
    bool undoIsFlag = false;
    unsigned long undoUntil = 0;

    int tab() const override { return 2; }

    std::set<String>& list() { return flags ? flaggedPrefixes : ownDevices; }
    bool undoShowing() const { return undoItem.length() && millis() < undoUntil; }

    void draw(bool full) override {
        if (!full) {
            // Only the undo strip changes on its own
            if (undoItem.length() && !undoShowing()) { undoItem = ""; uiInvalidate(); }
            return;
        }
        drawButton(tft, chipRect(0, 2), (String("Whitelist ") + ownDevices.size()).c_str(),
                   flags ? Col::PANEL : Col::INFO, flags ? Col::TEXT : TFT_BLACK, 2);
        drawButton(tft, chipRect(1, 2), (String("Flags ") + flaggedPrefixes.size()).c_str(),
                   flags ? Col::INFO : Col::PANEL, flags ? TFT_BLACK : Col::TEXT, 2);

        std::vector<String> items(list().begin(), list().end());
        int rows = listRows();
        int pages = std::max(1, ((int)items.size() + rows - 1) / rows);
        if (page >= pages) page = pages - 1;
        drawPageButtons(page > 0, page < pages - 1);

        int w = listW();
        for (int r = 0; r < rows; r++) {
            int idx = page * rows + r;
            rowItems[r] = idx < (int)items.size() ? items[idx] : String();
            int y = listY() + r * ROW_H;
            uint16_t bg = (r % 2) ? Col::BG : Col::PANEL;
            if (rowItems[r].length()) {
                tft.fillRect(0, y, w, ROW_H, bg);
                bool mac = rowItems[r].indexOf(':') >= 0;
                tft.setTextColor(flags ? (mac ? Col::ALERT : Col::WARN) : Col::TEXT, bg);
                tft.drawString(fitText(tft, rowItems[r], w - 56, 2), 8, y + 5, 2);
                drawButton(tft, removeRect(r), "X", Col::PANEL2, Col::TEXT, 2);
            } else if (r == 0) {
                tft.setTextColor(Col::MUTED, Col::BG);
                tft.drawString(flags ? "Flag list is empty" : "Nothing whitelisted yet", 8, y + 5, 2);
            }
        }

        if (undoShowing()) {
            int y = listY() + undoRow() * ROW_H;
            tft.fillRect(0, y, w, ROW_H, Col::PANEL2);
            tft.setTextColor(Col::TEXT, Col::PANEL2);
            tft.drawString(fitText(tft, String("Removed ") + undoItem, w - 96, 2), 8, y + 5, 2);
            drawButton(tft, undoButton(), "UNDO", Col::INFO, TFT_BLACK, 2);
        }
    }

    void touch(int x, int y) override {
        for (int c = 0; c < 2; c++) {
            if (chipRect(c, 2).hit(x, y)) {
                bool f = c == 1;
                if (f != flags) { flags = f; page = 0; uiInvalidate(); }
                return;
            }
        }
        if (pageUpRect().hit(x, y)) { if (page > 0) { page--; uiInvalidate(); } return; }
        if (pageDownRect().hit(x, y)) { page++; uiInvalidate(); return; }

        if (undoShowing() && undoButton().hit(x, y)) {
            (undoIsFlag ? flaggedPrefixes : ownDevices).insert(undoItem);
            undoIsFlag ? saveFlagged() : saveWhitelist();
            undoItem = "";
            uiInvalidate();
            return;
        }

        for (int r = 0; r < listRows(); r++) {
            if (!removeRect(r).hit(x, y) || !rowItems[r].length()) continue;
            if (undoShowing() && r == undoRow()) return;  // hidden under the undo strip
            list().erase(rowItems[r]);
            flags ? saveFlagged() : saveWhitelist();
            undoItem = rowItems[r];
            undoIsFlag = flags;
            undoUntil = millis() + UNDO_MS;
            uiInvalidate();
            return;
        }
    }
};

ListsScreen instance;
}  // namespace

Screen& listsScreen = instance;

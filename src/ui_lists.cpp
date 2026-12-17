// Lists: whitelist, flag list and safe places, with remove and a 6-second undo.
#include "ui_core.h"
#include "ui_screens.h"
#include "lists.h"
#include "position.h"
#include "zones.h"
#include <algorithm>
#include <set>
#include <vector>

namespace {

const unsigned long UNDO_MS = 6000;
enum Tab { WHITELIST = 0, FLAGS = 1, PLACES = 2 };

Rect removeRect(int r) { return {(int16_t)(listW() - 40), (int16_t)(listY() + r * ROW_H), 40, ROW_H}; }
Rect radiusRect(int r) { return {(int16_t)(listW() - 96), (int16_t)(listY() + r * ROW_H), 56, ROW_H}; }
int undoRow() { return listRows() - 1; }
Rect undoButton() { return {(int16_t)(listW() - 82), (int16_t)(listY() + undoRow() * ROW_H), 82, ROW_H}; }

struct ListsScreen : Screen {
    int tabIdx = WHITELIST;
    int page = 0;
    int rowIndex[MAX_ROWS];   // index into the shown list, -1 = empty, -2 = "save here" row
    std::vector<String> items;
    String undoItem;
    Zone undoZone;
    int undoTab = WHITELIST;
    unsigned long undoUntil = 0;

    int tab() const override { return 2; }

    std::set<String>& textList(int t) { return t == FLAGS ? flaggedPrefixes : ownDevices; }
    bool undoShowing() const { return undoItem.length() && millis() < undoUntil; }

    void draw(bool full) override {
        if (!full) {
            if (undoItem.length() && !undoShowing()) { undoItem = ""; uiInvalidate(); }
            return;
        }
        const char* names[3] = {"Ignored ", "Flags ", "Places "};
        size_t counts[3] = {ownDevices.size(), flaggedPrefixes.size(), zones.size()};
        for (int c = 0; c < 3; c++) {
            bool on = c == tabIdx;
            drawButton(tft, chipRect(c, 3), (String(names[c]) + counts[c]).c_str(),
                       on ? Col::INFO : Col::PANEL, on ? TFT_BLACK : Col::TEXT, 2);
        }

        // Rows: places get a "save here" row first
        int extra = tabIdx == PLACES ? 1 : 0;
        int n = tabIdx == PLACES ? (int)zones.size() : (int)textList(tabIdx).size();
        if (tabIdx != PLACES) items.assign(textList(tabIdx).begin(), textList(tabIdx).end());
        int rows = listRows();
        int total = n + extra;
        int pages = std::max(1, (total + rows - 1) / rows);
        if (page >= pages) page = pages - 1;
        drawPageButtons(page > 0, page < pages - 1);

        int w = listW();
        for (int r = 0; r < rows; r++) {
            int idx = page * rows + r - extra;
            int y = listY() + r * ROW_H;
            uint16_t bg = (r % 2) ? Col::BG : Col::PANEL;
            rowIndex[r] = idx < n ? idx : -1;
            if (idx == -1) {
                rowIndex[r] = -2;
                drawButton(tft, {0, (int16_t)y, (int16_t)w, ROW_H}, "+ Save this location (GPS + WiFi)", Col::OK, TFT_BLACK, 2);
            } else if (rowIndex[r] >= 0) {
                tft.fillRect(0, y, w, ROW_H, bg);
                if (tabIdx == PLACES) {
                    const Zone& z = zones[idx];
                    bool here = currentZone == idx;
                    tft.setTextColor(here ? Col::OK : Col::TEXT, bg);
                    String info = String(z.lat != 0 || z.lon != 0 ? " GPS" : "") + (z.bssids.size() ? String(" ") + z.bssids.size() + "AP" : "");
                    tft.drawString(fitText(tft, z.name + (here ? "*" : ""), portrait() ? w - 108 : w - 160, 2), 8, y + 5, 2);
                    if (!portrait()) {
                        tft.setTextColor(Col::MUTED, bg);
                        tft.drawString(info, w - 156, y + 9, 1);
                    }
                    drawButton(tft, radiusRect(r), (String(z.radiusM) + "m").c_str(), Col::PANEL2, Col::TEXT, 2);
                } else {
                    bool mac = items[idx].indexOf(':') >= 0;
                    tft.setTextColor(tabIdx == FLAGS ? (mac ? Col::ALERT : Col::WARN) : Col::TEXT, bg);
                    tft.drawString(fitText(tft, items[idx], w - 56, 2), 8, y + 5, 2);
                }
                drawButton(tft, removeRect(r), "X", Col::PANEL2, Col::TEXT, 2);
            } else if (r == extra && n == 0) {
                tft.setTextColor(Col::MUTED, Col::BG);
                tft.drawString(tabIdx == FLAGS ? "Flag list is empty"
                             : tabIdx == PLACES ? "No safe places yet" : "Nothing ignored yet", 8, y + 5, 2);
            }
        }
        if (tabIdx == PLACES && n > 0 && page == 0 && rows > n + 1) {
            int y = listY() + (n + 1) * ROW_H + 4;
            tft.setTextColor(Col::MUTED, Col::BG);
            tft.drawString("Tap a name to rename, the size to resize.", 8, y, 1);
            tft.drawString("* = you are here. Following and tracker", 8, y + 12, 1);
            tft.drawString("alerts pause inside (GPS circle or WiFi).", 8, y + 24, 1);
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
        for (int c = 0; c < 3; c++) {
            if (chipRect(c, 3).hit(x, y)) {
                if (c != tabIdx) { tabIdx = c; page = 0; uiInvalidate(); }
                return;
            }
        }
        if (pageUpRect().hit(x, y)) { if (page > 0) { page--; uiInvalidate(); } return; }
        if (pageDownRect().hit(x, y)) { page++; uiInvalidate(); return; }

        if (undoShowing() && undoButton().hit(x, y)) {
            if (undoTab == PLACES) { zones.push_back(undoZone); saveZones(); }
            else { textList(undoTab).insert(undoItem); undoTab == FLAGS ? saveFlagged() : saveWhitelist(); }
            undoItem = "";
            uiInvalidate();
            return;
        }
        if (x >= listW() || y < listY()) return;
        int r = (y - listY()) / ROW_H;
        if (r < 0 || r >= listRows()) return;
        if (undoShowing() && r == undoRow()) return;  // under the undo strip

        if (rowIndex[r] == -2) {
            if (addZoneHere()) uiInvalidate();
            return;
        }
        int idx = rowIndex[r];
        if (idx < 0) return;
        if (tabIdx == PLACES ? idx >= (int)zones.size() : idx >= (int)items.size()) return;  // lists reloaded

        if (removeRect(r).hit(x, y)) {
            undoTab = tabIdx;
            undoUntil = millis() + UNDO_MS;
            if (tabIdx == PLACES) {
                undoZone = zones[idx];
                undoItem = undoZone.name;
                zones.erase(zones.begin() + idx);
                saveZones();
            } else {
                undoItem = items[idx];
                textList(tabIdx).erase(undoItem);
                tabIdx == FLAGS ? saveFlagged() : saveWhitelist();
            }
            uiInvalidate();
        } else if (tabIdx == PLACES && radiusRect(r).hit(x, y)) {
            Zone& z = zones[idx];
            int next = 0;
            for (int i = 0; i < ZONE_RADIUS_COUNT; i++) if (ZONE_RADII[i] == z.radiusM) next = (i + 1) % ZONE_RADIUS_COUNT;
            z.radiusM = ZONE_RADII[next];
            saveZones();
            uiInvalidate();
        } else if (tabIdx == PLACES) {
            Zone& z = zones[idx];
            int next = 0;
            for (int i = 0; i < ZONE_NAME_COUNT; i++) if (z.name == ZONE_NAMES[i]) next = (i + 1) % ZONE_NAME_COUNT;
            z.name = ZONE_NAMES[next];
            saveZones();
            uiInvalidate();
        }
    }
};

ListsScreen instance;
}  // namespace

Screen& listsScreen = instance;

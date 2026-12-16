#pragma once
// Screens of the landscape UI and the manager that switches between them.
#include <Arduino.h>

struct Screen {
    // full: the content area was cleared, draw everything; otherwise refresh live data
    virtual void draw(bool full) = 0;
    virtual void touch(int x, int y) = 0;
    // Tab index highlighted in the tab bar, or -1 for a screen that covers it
    virtual int tab() const = 0;
    virtual ~Screen() {}
};

extern Screen& homeScreen;
extern Screen& devicesScreen;
extern Screen& listsScreen;
extern Screen& settingsScreen;
extern Screen& detailScreen;
extern Screen& alertScreen;

void uiShow(Screen& s);                 // switch screen (full redraw)
void uiShowDetail(const String& mac);   // open device detail over the current tab
void uiBack();                          // close detail: back to the tab it opened from
void uiInvalidate();                    // full redraw of the current screen
void uiApplyBrightness();
void uiApplyRotation();                 // after the orientation changes
void uiCalibrateTouch();                // run touch calibration for the current orientation
bool uiTouchCalibrated();               // current orientation has a measured calibration

// Device detail target
extern String detailMac;

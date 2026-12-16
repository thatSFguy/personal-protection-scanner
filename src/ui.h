#pragma once
#include <Arduino.h>

void uiBegin();                     // display, backlight, touch, splash screen
void uiSplashLine(const char* msg); // one line of boot progress on the splash screen
void uiSplashDone();                // leave the splash screen
void uiUpdate();                    // touch, alerts and drawing; call every loop
void uiRequestRedraw();             // data changed: redraw the current screen

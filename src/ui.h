#pragma once
#include <Arduino.h>

// Two implementations: the touch screen of the CYD (ui*.cpp) and the OLED of the XIAO (oled/)
void uiBegin();                     // display, backlight, touch, splash screen
void uiSplashLine(const char* msg); // one line of boot progress on the splash screen
void uiSplashDone();                // leave the splash screen
void uiUpdate();                    // touch, alerts and drawing; call every loop
void uiRequestRedraw();             // data changed: redraw the current screen
void uiInvalidate();
bool uiSerialCommand(const String& line);  // display tests over serial; false if not one                // lists or settings changed: redraw everything

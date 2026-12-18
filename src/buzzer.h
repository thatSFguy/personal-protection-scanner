#pragma once
#include <Arduino.h>
#include "alerts.h"

// Passive buzzer or small speaker on the SPEAKER connector (onboard amplifier).
// Off by default: Settings > Buzzer cycles Off / Low / High.
void buzzerBegin();
void buzzerUpdate();               // call from loop(); plays patterns without blocking
void buzzerAlert(AlertKind kind);  // pattern for a new alert (does nothing when Off)
void buzzerTest();                 // short beep, after changing the setting
void buzzerBoot();                 // rising chirp when the scanner is ready (silent when Off)

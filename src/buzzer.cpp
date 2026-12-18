#include "buzzer.h"
#include "config.h"

// Speaker pins, set with build flags. Defaults fit the 2.8" ESP32-32E CYD (USB-C):
// the amplifier input is IO26 and IO4 enables the amplifier (LOW = on).
// The micro-USB ESP32-2432S028R has the speaker on IO26 too, but IO4 is its red LED:
// build it with -D SPEAKER_EN_PIN=-1.
#ifndef SPEAKER_PIN
#define SPEAKER_PIN 26
#endif
#ifndef SPEAKER_EN_PIN
#define SPEAKER_EN_PIN 4
#endif
#ifndef SPEAKER_EN_ON
#define SPEAKER_EN_ON LOW
#endif

static const int TONE_CHANNEL = 2;  // channel 0 is the backlight; 2 uses a different timer

struct Note { uint16_t hz; uint16_t ms; };  // hz 0 = silence
static const Note TRACKER[] = {{2000, 120}, {0, 60}, {2500, 120}, {0, 60}, {3000, 160}};
static const Note FOLLOWING[] = {{2500, 200}, {0, 120}, {2500, 200}};
static const Note FLAGGED[] = {{1800, 400}, {0, 150}, {1800, 400}};
static const Note SURVEILLANCE[] = {{3000, 80}, {0, 50}, {2200, 80}, {0, 50}, {3000, 80}, {0, 50}, {2200, 80}};
static const Note TEST[] = {{2700, 100}};
static const Note BOOT[] = {{1500, 90}, {0, 40}, {2200, 90}, {0, 40}, {3000, 140}};

static const Note* playing = nullptr;
static int count = 0, noteIndex = 0;
static unsigned long noteEnd = 0;

static void ampEnable(bool on) {
    if (SPEAKER_EN_PIN < 0) return;
    digitalWrite(SPEAKER_EN_PIN, on ? SPEAKER_EN_ON : !SPEAKER_EN_ON);
}

static void startNote(const Note& n) {
    if (n.hz == 0) {
        ledcWrite(TONE_CHANNEL, 0);
    } else {
        ledcWriteTone(TONE_CHANNEL, n.hz);          // 10-bit, 50% duty = loudest
        if (cfg.buzzer == 1) ledcWrite(TONE_CHANNEL, 0x30);  // Low: narrow pulses
    }
    noteEnd = millis() + n.ms;
}

static void play(const Note* notes, int n) {
    if (cfg.buzzer == 0) return;
    playing = notes;
    count = n;
    noteIndex = 0;
    ampEnable(true);
    startNote(notes[0]);
}

void buzzerBegin() {
    if (SPEAKER_EN_PIN >= 0) pinMode(SPEAKER_EN_PIN, OUTPUT);
    ampEnable(false);  // amplifier off when silent: no hiss, less current
    ledcSetup(TONE_CHANNEL, 2000, 10);
    ledcAttachPin(SPEAKER_PIN, TONE_CHANNEL);
    ledcWrite(TONE_CHANNEL, 0);
}

void buzzerUpdate() {
    if (!playing || (long)(millis() - noteEnd) < 0) return;
    if (++noteIndex < count) {
        startNote(playing[noteIndex]);
        return;
    }
    ledcWrite(TONE_CHANNEL, 0);
    ampEnable(false);
    playing = nullptr;
}

void buzzerAlert(AlertKind kind) {
    switch (kind) {
        case AlertKind::Tracker:   play(TRACKER, sizeof(TRACKER) / sizeof(Note)); break;
        case AlertKind::Following: play(FOLLOWING, sizeof(FOLLOWING) / sizeof(Note)); break;
        case AlertKind::Flagged:   play(FLAGGED, sizeof(FLAGGED) / sizeof(Note)); break;
        case AlertKind::Surveillance: play(SURVEILLANCE, sizeof(SURVEILLANCE) / sizeof(Note)); break;
        default: break;
    }
}

void buzzerTest() { play(TEST, 1); }
void buzzerBoot() { play(BOOT, sizeof(BOOT) / sizeof(Note)); }

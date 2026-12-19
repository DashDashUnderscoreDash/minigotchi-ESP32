#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <pgmspace.h>

// Dashkeebs triangle mark (16x16): 1 = black ink on e-ink, 0 = white background.
static const uint8_t kDashTriangleLogo16x16[32] PROGMEM = {
  0x01, 0x80, 0x03, 0xC0, 0x02, 0x40, 0x06, 0x60,
  0x04, 0x20, 0x0C, 0x30, 0x08, 0x10, 0x18, 0x18,
  0x10, 0x08, 0x30, 0x0C, 0x27, 0xE4, 0x60, 0x06,
  0x40, 0x02, 0xC0, 0x03, 0x80, 0x01, 0xFF, 0xFF
};

enum class PwnMood : uint8_t {
  AWAKE,
  SCANNING,
  AP_MODE,
  HAPPY_LVLUP,
  LOW_BAT,
  SLEEPING
};

struct PwnState {
  uint16_t level = 1;
  uint32_t exp = 0;
  uint32_t sleepCount = 0;
  uint16_t peakAPs = 0;
  bool justLeveledUp = false;
  bool wokeFromSleep = false;
  uint8_t lastPhraseIdx = 255;
  char speech[24] = "sniffing 2.4g...";
};

namespace PwnUI {

inline uint32_t expForLevel(uint16_t lv) {
  return 100UL * lv;
}

inline void loadState(PwnState& st) {
  Preferences prefs;
  if (!prefs.begin("pwnachu", true)) return;
  st.level = prefs.getUShort("lv", 1);
  st.exp = prefs.getUInt("exp", 0);
  st.sleepCount = prefs.getUInt("sleeps", 0);
  st.peakAPs = prefs.getUShort("peak_ap", 0);
  prefs.end();
  if (st.level == 0) st.level = 1;
}

inline void saveState(const PwnState& st) {
  Preferences prefs;
  if (!prefs.begin("pwnachu", false)) return;
  prefs.putUShort("lv", st.level);
  prefs.putUInt("exp", st.exp);
  prefs.putUInt("sleeps", st.sleepCount);
  prefs.putUShort("peak_ap", st.peakAPs);
  prefs.end();
}

inline void grantExp(PwnState& st, uint32_t delta) {
  st.exp += delta;
  bool leveled = false;
  while (st.exp >= expForLevel(st.level)) {
    st.exp -= expForLevel(st.level);
    st.level++;
    leveled = true;
  }
  if (leveled) {
    st.justLeveledUp = true;
    saveState(st);
  }
}

inline void recordSleepWake(PwnState& st, bool enteringSleep) {
  if (enteringSleep) {
    st.sleepCount++;
    st.wokeFromSleep = true;
    saveState(st);
  }
}

inline uint8_t expPercent(const PwnState& st) {
  uint32_t need = expForLevel(st.level);
  if (need == 0) return 0;
  uint32_t pct = (st.exp * 100UL) / need;
  return pct > 100 ? 100 : static_cast<uint8_t>(pct);
}

inline const char* asciiFace(PwnMood mood) {
  switch (mood) {
    case PwnMood::SLEEPING:    return "(-.-)";
    case PwnMood::LOW_BAT:     return "(-_-)";
    case PwnMood::AP_MODE:     return "(>_<)";
    case PwnMood::HAPPY_LVLUP: return "(^v^)";
    case PwnMood::SCANNING:    return "(o_o)";
    case PwnMood::AWAKE:
    default:                   return "(^-^)";
  }
}

inline const char* pickSpeech(PwnState& st, PwnMood mood, uint16_t apCount) {
  if (mood == PwnMood::SLEEPING) {
    snprintf(st.speech, sizeof(st.speech), "ZZZ");
    return st.speech;
  }
  if (st.justLeveledUp) {
    st.justLeveledUp = false;
    snprintf(st.speech, sizeof(st.speech), "lv up! flex");
    return st.speech;
  }
  if (st.wokeFromSleep) {
    st.wokeFromSleep = false;
    static const char* const kWakePool[] = {
      "rebooted. hungry",
      "dreamt in 2.4ghz",
      "awake (#%lu)"
    };
    uint8_t idx = static_cast<uint8_t>(random(0, 3));
    if (idx == 2) {
      snprintf(st.speech, sizeof(st.speech), kWakePool[2], static_cast<unsigned long>(st.sleepCount));
    } else {
      snprintf(st.speech, sizeof(st.speech), "%s", kWakePool[idx]);
    }
    return st.speech;
  }
  if (mood == PwnMood::LOW_BAT) {
    snprintf(st.speech, sizeof(st.speech), "feed me 3.7v");
    return st.speech;
  }
  if (mood == PwnMood::AP_MODE) {
    snprintf(st.speech, sizeof(st.speech), "192.168.4.1");
    return st.speech;
  }

  static const char* const kPool[] = {
    "sniffing 2.4g...",
    "channel hop!",
    "peak ap: %u",
    "any handshakes?",
    "quiet rf..."
  };
  const uint8_t count = sizeof(kPool) / sizeof(kPool[0]);
  uint8_t idx = static_cast<uint8_t>(random(0, count));
  if (idx == st.lastPhraseIdx) idx = (idx + 1) % count;
  st.lastPhraseIdx = idx;

  if (idx == 2) {
    uint16_t peak = apCount > st.peakAPs ? apCount : st.peakAPs;
    snprintf(st.speech, sizeof(st.speech), kPool[idx], peak);
  } else {
    snprintf(st.speech, sizeof(st.speech), "%s", kPool[idx]);
  }
  return st.speech;
}

}  // namespace PwnUI

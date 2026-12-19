/*
* Minigotchi: An even smaller Pwnagotchi
* Copyright (C) 2026 dj1ch
*
* This program is free software: you can redistribute it and/or modify
* it under the terms of the GNU General Public License as published by
* the Free Software Foundation, either version 3 of the License, or
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License for more details.
*
* You should have received a copy of the GNU General Public License
* along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

/**
 * minigotchi-ESP32.ino: everything implemented here
*/

#include "config.h"
#include "minigotchi.h"
#include "display.h"
#include "pwnachu_ui.h"
#include "logger.h"
#include "webui.h"
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>

/** developer note:
 *
 * This will lead people to the install guide.
 *
 */

#ifndef CONFIGURED
#error "Please configure your Minigotchi! See the install guide for more details. Link: https://github.com/dj1ch/minigotchi-ESP32/blob/main/INSTALL.md"
#endif

Config config;
Minigotchi minigotchi;

/* ======================================================================
 *  PRG button (GPIO0) gesture handling  -- Dash custom
 *
 *  The main loop() blocks for seconds at a time inside the WiFi
 *  sniff/deauth/BLE work, so polling the button there misses presses.
 *  Instead we capture every edge in a GPIO interrupt (timestamped with
 *  millis()) and only interpret the gesture in processButton(). That
 *  makes the gestures reliable even while the loop is busy.
 *
 *    single tap   -> force a full e-ink refresh
 *    double tap   -> enter OTA update mode (AP + web updater)
 *    hold 2s      -> deep sleep (tap PRG to wake)
 * ====================================================================== */

static const gpio_num_t PRG_GPIO        = GPIO_NUM_0;
static const int        PRG_BUTTON_PIN  = 0;
static const uint32_t   DEBOUNCE_MS     = 30;    // ignore edges closer than this
static const uint32_t   TAP_MAX_MS      = 400;   // press shorter than this = a tap
static const uint32_t   DOUBLE_GAP_MS   = 400;   // 2nd tap must land within this of the 1st
static const uint32_t   SLEEP_HOLD_MS   = 2000;  // hold this long = sleep

// shared with the ISR
static volatile bool     g_pressed     = false;
static volatile uint32_t g_pressStart  = 0;
static volatile uint32_t g_lastEdge    = 0;
static volatile uint8_t  g_tapCount    = 0;
static volatile uint32_t g_lastTapMs   = 0;
static volatile bool     g_longPress   = false;  // a >=2s hold completed during a blocked section
static volatile bool     g_enterUpdate = false;  // double tap requested update mode

static void IRAM_ATTR prgIsr() {
  uint32_t now = millis();
  if (now - g_lastEdge < DEBOUNCE_MS) return;    // debounce
  g_lastEdge = now;

  bool low = (gpio_get_level(PRG_GPIO) == 0);    // button pulls GPIO0 low
  if (low) {
    g_pressed    = true;
    g_pressStart = now;
  } else {
    if (!g_pressed) return;
    g_pressed = false;
    uint32_t dur = now - g_pressStart;
    if (dur >= SLEEP_HOLD_MS) {
      g_longPress = true;                        // long hold, handled in processButton
    } else if (dur <= TAP_MAX_MS) {
      g_tapCount++;                              // count a tap
      g_lastTapMs = now;
    }
    // a press between TAP_MAX_MS and SLEEP_HOLD_MS is intentionally ignored
  }
}

// forward decls
static void enterSleep();
static void enterUpdateMode();

static void processButton() {
  uint32_t now = millis();

  // live hold: button still down past the threshold -> sleep now
  if (g_pressed && (now - g_pressStart >= SLEEP_HOLD_MS)) {
    enterSleep();                                // does not return (deep sleep)
  }

  // a hold that completed while the loop was blocked
  if (g_longPress) {
    g_longPress = false;
    enterSleep();
  }

  // resolve taps once the double-tap window has closed and the button is up
  if (g_tapCount > 0 && !g_pressed && (now - g_lastTapMs >= DOUBLE_GAP_MS)) {
    uint8_t taps = g_tapCount;
    g_tapCount = 0;
    if (taps >= 2) {
      g_enterUpdate = true;                      // double tap -> update mode
    } else {
      Display::requestFullRefresh();             // single tap -> full refresh
    }
  }
}

/**
 * Deep sleep. The e-ink keeps the last image with no power, so we leave a
 * "sleeping" face on screen. Wakes on PRG (GPIO0 low) via ext0, which the
 * ESP32-S3 supports on RTC-capable pins (GPIO0 is one).
 */
static void enterSleep() {
  detachInterrupt(digitalPinToInterrupt(PRG_BUTTON_PIN));
  Logger::flush();

  Display::requestFullRefresh();
  Display::updateDisplay("(-.-)", "zzz... tap PRG to wake");
  delay(1500);                                   // let the e-ink finish its full refresh & latch

  // wait for release so the press that triggered sleep doesn't instantly wake us
  while (gpio_get_level(PRG_GPIO) == 0) { delay(10); }
  delay(100);

  rtc_gpio_pullup_en(PRG_GPIO);                  // hold GPIO0 high during sleep so a press reads low
  rtc_gpio_pulldown_dis(PRG_GPIO);
  esp_sleep_enable_ext0_wakeup(PRG_GPIO, 0);     // wake when GPIO0 goes low
  esp_deep_sleep_start();                        // never returns; wake = full reboot
}

/**
 * Stop the pwn activity and hand off to the web updater (blocks until the
 * upload completes and the device reboots).
 */
static void enterUpdateMode() {
  detachInterrupt(digitalPinToInterrupt(PRG_BUTTON_PIN));
  Logger::flush();
  Minigotchi::monStop();                         // leave promiscuous/monitor mode
  WiFi.disconnect(false, true);
  WebUI::startUpdateMode();                      // AP + /update server; shows UPDATE MODE screen
}

void setup() {
  Serial.begin(config.baud);
  pinMode(PRG_BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PRG_BUTTON_PIN), prgIsr, CHANGE);
  minigotchi.boot();
}

/** developer note:
 *
 * everything should have been moved to minigotchi.cpp
 * as the program becomes more complicated, it gets easier to maintain all the main features in one file
 *
*/

void loop() {
  // handle button gestures first (may sleep or jump to update mode)
  processButton();
  if (g_enterUpdate) {
    g_enterUpdate = false;
    enterUpdateMode();                           // does not return (reboots after OTA)
  }

  Logger::tick();

    // current epoch
    minigotchi.epoch();

    // cycle channels at start of loop
    minigotchi.cycle();

    // the longer we are on this channel, the more likely we're gonna see a pwnagotchi on this channel
    // get local payload from local pwnagotchi, send raw frame if one is found
    minigotchi.detect();

    // replay messages shown during callback
    minigotchi.displayCheck();

    // advertise our presence with the help of pwngrid compatible beacon frames (probably the most confusing part lmao)
    minigotchi.advertise();

    // deauth random access point
    minigotchi.deauth();

    // ble spam
    minigotchi.spam();
}

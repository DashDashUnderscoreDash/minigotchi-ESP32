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
#include <esp_sleep.h>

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

// PRG button (GPIO 0) deep sleep helper
static const int PRG_BUTTON_PIN = 0;
static const unsigned long SLEEP_HOLD_MS = 2000;
static unsigned long prgPressStart = 0;

static void checkPowerButton() {
  if (digitalRead(PRG_BUTTON_PIN) == LOW) {
    if (prgPressStart == 0) {
      prgPressStart = millis();
    } else if (millis() - prgPressStart >= SLEEP_HOLD_MS) {
      Logger::flush();
      Display::updateDisplay("(-_-) zZ", "Sleeping... press PRG");
      delay(400);
      while (digitalRead(PRG_BUTTON_PIN) == LOW) {
        delay(10);
      }
      esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
      esp_deep_sleep_start();
    }
  } else {
    prgPressStart = 0;
  }
}

void setup() {
    Serial.begin(config.baud);
    pinMode(PRG_BUTTON_PIN, INPUT_PULLUP);
  minigotchi.boot();
}

/** developer note:
 *
 * everything should have been moved to minigotchi.cpp
 * as the program becomes more complicated, it gets easier to maintain all the main features in one file
 *
*/

void loop() {
  checkPowerButton();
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

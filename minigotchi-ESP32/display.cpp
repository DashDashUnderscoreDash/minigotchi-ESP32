#include "pwnachu_ui.h"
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
 * display.cpp: handles display support
 */

#include "display.h"

#if disp && HELTEC_WP_V1_2
EInkDisplay_WirelessPaperV1_2 *Display::wp_display = nullptr;
#endif

/**
 * With a tad bit of magic you can now select which drivers to use,
 * as well as save a crap ton of program space.
 *
 * In other words, this makes it so that code is simply not used
 * if the user doesn't specify that code for it
 *
 * Configurations are VERY CASE SENSITIVE because of this.
 * 
 * Arguably one of the worst code of all time, but it's sorta the 
 * only way that I can think of to make it "easy" to add new displays
 * without needing to rewrite a ton of code. Genuinely a pain to compile
 * because one LITTLE change makes everything recompile.
 */

// RTOS related things
std::queue<DisplayMessage> Display::displayQueue;
DisplayMessage Display::displayMsgBuf = {"", "", false};
DisplayMessage Display::currentMsg = {"", "", false};

bool Display::showingMsg = false;
unsigned long Display::lastUpdate = 0;
unsigned long Display::delayTime = 500;

#if disp

#if M5STICKCP || M5STICKCP2 || T_DISPLAY_S3 || CYD
TFT_eSPI tft;
#endif

#if SSD1306 || WEMOS_OLED_SHIELD
Adafruit_SSD1306 *Display::ssd1306_adafruit_display = nullptr;
#endif

#if SSD1305
Adafruit_SSD1305 *Display::ssd1305_adafruit_display = nullptr;
#endif

#if IDEASPARK_SSSD1306
U8G2_SSD1306_128X64_NONAME_F_SW_I2C *Display::ssd1306_ideaspark_display =
    nullptr;
#endif

#if SH1106
U8G2_SH1106_128X64_NONAME_F_SW_I2C *Display::sh1106_adafruit_display = nullptr;
#endif

#if ESP32_C3_OLED
U8G2_SSD1306_128X64_NONAME_F_HW_I2C *Display::ssd1306_esp32_c3_display = nullptr;
#endif

#if M5STICKCP || M5STICKCP2 || T_DISPLAY_S3 || CYD
TFT_eSPI *Display::tft_display = nullptr;
#endif

#endif

String Display::storedFace = "";
String Display::previousFace = "";

String Display::storedText = "";
String Display::previousText = "";

/**
 * Deletes any pointers if used
 */
Display::~Display() {
#if disp

#if SSD1306 || WEMOS_OLED_SHIELD
  if (ssd1306_adafruit_display) {
    delete ssd1306_adafruit_display;
  }
#endif

#if SSD1305
  if (ssd1305_adafruit_display) {
    delete ssd1305_adafruit_display;
  }
#endif

#if IDEASPARK_SSD1306
  if (ssd1306_ideaspark_display) {
    delete ssd1306_ideaspark_display;
  }
#endif

#if SH1106
  if (sh1106_adafruit_display) {
    delete sh1106_adafruit_display;
  }
#endif

#if M5STICKCP || M5STICKCP2 || T_DISPLAY_S3 || CYD
  if (tft_display) {
    delete tft_display;
  }
#endif

#endif
}

/**
 * Function to initialize the screen ONLY.
 */
#if disp && HELTEC_WP_V1_2
static volatile bool wp_force_full_refresh = false;
static PwnState wp_pwn_state;
static bool wp_pwn_loaded = false;
static unsigned long wp_last_refresh = 0;
static const unsigned long WP_REFRESH_COOLDOWN_MS = 15000;
static String wp_last_face = "";
static String wp_last_text = "";

/* Heltec Wireless Paper battery sense:
 *   VBAT --[ /2 divider + P-MOSFET ]--> GPIO20 (ADC_IN)
 *   gate = GPIO19 (ADC_CTRL): drive LOW to enable the divider.
 * GPIO20 is an ADC2 pin, which the active WiFi radio can briefly lock, so we
 * sample several times and ignore failed (zero) reads. Returns VBAT in mV, or
 * -1 if it couldn't get a reading this round. */
static const int WP_ADC_CTRL = 19;
static const int WP_ADC_IN   = 20;

static int wp_read_battery_mv() {
    pinMode(WP_ADC_CTRL, OUTPUT);
    digitalWrite(WP_ADC_CTRL, LOW);        // enable divider (P-MOSFET on)
    delay(10);
    uint32_t sum = 0;
    int good = 0;
    for (int i = 0; i < 16; i++) {
        uint32_t mv = analogReadMilliVolts(WP_ADC_IN);  // 0 if ADC2 busy w/ WiFi
        if (mv > 100) { sum += mv; good++; }
        delay(2);
    }
    digitalWrite(WP_ADC_CTRL, HIGH);       // disconnect divider to save power
    if (good == 0) return -1;
    return (int)((sum / good) * 2);        // undo the /2 divider -> VBAT mV
}

/* Rough LiPo state-of-charge: 4.20V = 100%, 3.30V = 0%. -1 if no reading. */
static int wp_battery_pct() {
    int mv = wp_read_battery_mv();
    if (mv < 0) return -1;
    if (mv > 4200) mv = 4200;
    if (mv < 3300) mv = 3300;
    return (int)((mv - 3300) * 100 / (4200 - 3300));
}

static void wp_render_og(EInkDisplay_WirelessPaperV1_2 *disp_ptr, const String &face, const String &text, bool force = false) {
    if (disp_ptr == nullptr) return;
    unsigned long now = millis();

    if (!wp_pwn_loaded) {
        PwnUI::loadState(wp_pwn_state);
        wp_pwn_loaded = true;
    }
    // Start at 0 so the very first render after boot is a clean full wipe
    static unsigned long lastFullRefresh = 0;
    bool manualFull = wp_force_full_refresh;
    if (manualFull) {
        wp_force_full_refresh = false;
        force = true;
    }
    bool doFullRefresh = manualFull || (lastFullRefresh == 0) || (now - lastFullRefresh >= 300000UL); // Every 5 minutes

    if (!force && !doFullRefresh && (now - wp_last_refresh < WP_REFRESH_COOLDOWN_MS) && face == wp_last_face && text == wp_last_text) {
        return;
    }
    if (!force && !doFullRefresh && (now - wp_last_refresh < WP_REFRESH_COOLDOWN_MS)) {
        return;
    }

    wp_last_refresh = now;
    wp_last_face = face;
    wp_last_text = text;

    if (doFullRefresh) {
        disp_ptr->fastmodeOff();
        lastFullRefresh = now;
    }

    disp_ptr->clearMemory();

    // Top status bar (250x122, top-left aligned via setCursorTopLeft)
    disp_ptr->setTextSize(1);
    const char *ch_aps = "CH * APS 0";
    disp_ptr->setCursorTopLeft(ch_aps, 6, 4);
    disp_ptr->print(ch_aps);

    unsigned long secs = now / 1000;
    unsigned long mins = secs / 60;
    unsigned long hrs = mins / 60;
    char uptime_str[16];
    snprintf(uptime_str, sizeof(uptime_str), "UP %02lu:%02lu:%02lu", hrs, mins % 60, secs % 60);
    disp_ptr->setCursorTopLeft(uptime_str, 164, 4);
    disp_ptr->print(uptime_str);

    disp_ptr->drawLine(0, 16, 250, 16, BLACK);

    // Sub-header & upper-right 16x16 logo (clear of bubble)
    disp_ptr->setTextSize(1);
    const char *brand = "minigotchi>";
    disp_ptr->setCursorTopLeft(brand, 6, 20);
    disp_ptr->print(brand);
    disp_ptr->drawBitmap(228, 19, kDashTriangleLogo16x16, 16, 16, BLACK);

    // Left column: framed ASCII face box + Lv/EXP bar
    const int boxX = 6, boxY = 32, boxW = 100, boxH = 40;
    disp_ptr->drawRect(boxX, boxY, boxW, boxH, BLACK);
    disp_ptr->setTextSize(2);
    uint16_t faceW = disp_ptr->getTextWidth(face);
    int faceX = boxX + ((int)boxW - (int)faceW) / 2;
    if (faceX < boxX + 4) faceX = boxX + 4;
    disp_ptr->setCursorTopLeft(face, faceX, boxY + 10);
    disp_ptr->print(face);

    disp_ptr->setTextSize(1);
    String lv_str = String("Lv") + String(wp_pwn_state.level);
    disp_ptr->setCursorTopLeft(lv_str, 6, 80);
    disp_ptr->print(lv_str);
    const char *exp_lbl = "EXP";
    disp_ptr->setCursorTopLeft(exp_lbl, 30, 80);
    disp_ptr->print(exp_lbl);
    const int barX = 54, barY = 78, barW = 52, barH = 12;
    disp_ptr->drawRect(barX, barY, barW, barH, BLACK);
    uint16_t expMax = PwnUI::expForLevel(wp_pwn_state.level);
    if (expMax > 0 && wp_pwn_state.exp > 0) {
        uint16_t fillW = (uint16_t)((barW - 4) * min<uint16_t>(wp_pwn_state.exp, expMax) / expMax);
        if (fillW > 0) disp_ptr->fillRect(barX + 2, barY + 2, fillW, barH - 4, BLACK);
    }

    // Right column: speech box (left of 16x16 logo) + non-duplicated stats
    const int bubX = 118, bubY = 21, bubW = 104, bubH = 20;
    disp_ptr->drawRect(bubX, bubY, bubW, bubH, BLACK);
    String bubble = text.length() > 0 ? text : String(wp_pwn_state.speech);
    while (bubble.length() > 1 && disp_ptr->getTextWidth(bubble) > (uint16_t)(bubW - 8)) {
        bubble = bubble.substring(0, bubble.length() - 2) + ".";
    }
    disp_ptr->setCursorTopLeft(bubble, bubX + 4, bubY + 5);
    disp_ptr->print(bubble);

    String peak_str = String("Peak APs: ") + String(wp_pwn_state.peakAPs);
    disp_ptr->setCursorTopLeft(peak_str, 118, 54);
    disp_ptr->print(peak_str);
    const char *mode_str = "Mode: AUTO";
    disp_ptr->setCursorTopLeft(mode_str, 118, 66);
    disp_ptr->print(mode_str);
    String sp = String(wp_pwn_state.speech);
    while (sp.length() > 1 && disp_ptr->getTextWidth(sp) > (uint16_t)(244 - 118)) {
        sp = sp.substring(0, sp.length() - 2) + ".";
    }
    disp_ptr->setCursorTopLeft(sp, 118, 78);
    disp_ptr->print(sp);

    // Bottom status area (2 clean rows, no AUTO collision)
    disp_ptr->drawLine(0, 96, 250, 96, BLACK);
    const char *pkt_str = "PKT 0.0/s";
    disp_ptr->setCursorTopLeft(pkt_str, 6, 100);
    disp_ptr->print(pkt_str);
    char bat_str[12];
    int batPct = wp_battery_pct();
    if (batPct >= 0) snprintf(bat_str, sizeof(bat_str), "BAT %d%%", batPct);
    else             snprintf(bat_str, sizeof(bat_str), "BAT --%%");
    disp_ptr->setCursorTopLeft(bat_str, 192, 100);
    disp_ptr->print(bat_str);

    const char *prg_str = "PRG:RFR/ZZZ";
    disp_ptr->setCursorTopLeft(prg_str, 6, 111);
    disp_ptr->print(prg_str);
    const char *auto_str = "AUTO";
    disp_ptr->setCursorTopLeft(auto_str, 218, 111);
    disp_ptr->print(auto_str);

    disp_ptr->update();

    if (doFullRefresh) {
        disp_ptr->fastmodeOn();
    }
}
#endif

void Display::startScreen() {
#if disp && HELTEC_WP_V1_2
  if (wp_display == nullptr) {
    wp_display = new EInkDisplay_WirelessPaperV1_2();
  }
  wp_display->landscape();
  wp_display->fastmodeOn();
  wp_render_og(wp_display, "(o_o)", "minigotchi booting...", true);
  return;
#endif
// holy preprocessors... thank god for inventing them.
// remember... the only way to prevent AI from fucking up your code is by
// writing it yourself. and for whoever is reading this, do NOT indent
// preprocessors it looks stupid.
#if disp
  if (Config::display) {
    if (Config::screen == "SSD1306") {
#if SSD1306
      ssd1306_adafruit_display =
          new Adafruit_SSD1306(SSD1306_SCREEN_WIDTH, SSD1306_SCREEN_HEIGHT,
                               &Wire, SSD1306_OLED_RESET);
      delay(100);
      ssd1306_adafruit_display->begin(SSD1306_SWITCHCAPVCC,
                                      0x3C); // for the 128x64 displays
      delay(100);
#endif
    } else if (Config::screen == "WEMOS_OLED_SHIELD") {
#if WEMOS_OLED_SHIELD
      ssd1306_adafruit_display =
          new Adafruit_SSD1306(WEMOS_OLED_SHIELD_OLED_RESET);
      delay(100);
      ssd1306_adafruit_display->begin(
          SSD1306_SWITCHCAPVCC,
          0x3C); // initialize with the I2C addr 0x3C (for the 64x48)
      delay(100);
#endif
    } else if (Config::screen == "SSD1305") {
#if SSD1305
      ssd1305_adafruit_display = new Adafruit_SSD1305(
          SSD1305_SCREEN_WIDTH, SSD1305_SCREEN_HEIGHT, &SPI, SSD1305_OLED_DC,
          SSD1305_OLED_RESET, SSD1305_OLED_CS, 7000000UL);
      ssd1305_adafruit_display->begin(SSD1305_I2C_ADDRESS,
                                      0x3c); // initialize with the
      // I2C addr 0x3C (for the 64x48)
      delay(100);
#endif
    } else if (Config::screen == "IDEASPARK_SSD1306") {
#if IDEASPARK_SSD1306
      ssd1306_ideaspark_display = new U8G2_SSD1306_128X64_NONAME_F_SW_I2C(
          U8G2_R0, IDEASPARK_SSD1306_SCL, IDEASPARK_SSD1306_SDA, U8X8_PIN_NONE);
      delay(100);
      ssd1306_ideaspark_display->begin();
      delay(100);
#endif
    } else if (Config::screen == "SH1106") {
#if SH1106
      sh1106_adafruit_display = new U8G2_SH1106_128X64_NONAME_F_SW_I2C(
          U8G2_R0, SH1106_SCL, SH1106_SDA, U8X8_PIN_NONE);
      delay(100);
      sh1106_adafruit_display->begin();
      delay(100);
#endif
    } else if (Config::screen == "CYD") {
#if CYD
      tft_display = &tft;
      tft.begin();
      tft.setRotation(1);
      delay(100);
#endif
    } else if (Config::screen == "T_DISPLAY_S3") {
#if T_DISPLAY_S3
      tft_display = &tft;
      tft.begin();
      tft.setRotation(1);
      delay(100);
#endif
    }

    // initialize w/ delays to prevent crash
    if (Config::screen == "SSD1306") {
#if SSD1306
      if (ssd1306_adafruit_display != nullptr) {
        ssd1306_adafruit_display->display();
        delay(100);
        ssd1306_adafruit_display->clearDisplay();
        delay(100);
        ssd1306_adafruit_display->setTextColor(WHITE);
        delay(100);
      }
#endif
    } else if (Config::screen == "SSD1305") {
#if SSD1305
      if (ssd1305_adafruit_display != nullptr) {
        ssd1305_adafruit_display->display();
        delay(100);
        ssd1305_adafruit_display->clearDisplay();
        delay(100);
        ssd1305_adafruit_display->setTextColor(WHITE);
        delay(100);
      }
#endif
    } else if (Config::screen == "IDEASPARK_SSD1306") {
#if IDEASPARK_SSD1306
      if (ssd1306_ideaspark_display != nullptr) {
        ssd1306_ideaspark_display->clearBuffer();
        delay(100);
      }
#endif
    } else if (Config::screen == "SH1106") {
// ts pointers pmo
#if SH1106
      if (sh1106_adafruit_display != nullptr) {
        sh1106_adafruit_display->clearBuffer();
        delay(100);
      }
#endif
    } else if (Config::screen == "ESP32_C3_OLED") {
#if ESP32_C3_OLED
      // handling is to be done similarly to the ideaspark ssd1306
      ssd1306_esp32_c3_display = new U8G2_SSD1306_128X64_NONAME_F_HW_I2C(U8G2_R0, ESP32_C3_OLED_RESET, ESP32_C3_OLED_SCL, ESP32_C3_OLED_SDA);
      delay(100);
      ssd1306_esp32_c3_display->begin();
      delay(100);
      ssd1306_esp32_c3_display->clearBuffer();
      delay(100);      
#endif
    } else if (Config::screen == "M5STICKCP" ||
               Config::screen == "M5STICKCP2" ||
               Config::screen == "M5CARDPUTER") {
      // holy fuck that's ugly
#if M5STICKCP || M5STICKCP2 || M5CARDPUTER
      tft.setRotation(1);
      tft.begin();
      delay(100);
      tft.setRotation(1);
      delay(100);
      tft.fillScreen(TFT_BLACK);
      delay(100);
      tft.setTextColor(TFT_WHITE);
      delay(100);
      tft.setTextSize(2);
      delay(100);
#endif
    } else if (Config::screen == "M5ATOMS3" || Config::screen == "M5ATOMSR3") {
#if M5ATOMS3 || M5ATOMSR3
      M5.begin();
      M5.Display.clear();
      M5.Display.fillScreen(TFT_BLACK);
      M5.Display.setTextColor(TFT_WHITE);
      M5.Display.setTextSize(4);
      M5.Display.setTextFont(1);
      delay(100);
#endif
    }
  }
#endif
}

/**
 * Abbreviates text to save screen space
 * @param in The input string to abbreviate
 * @return The abbreviated string
 */
String Display::abbreviateText(const String &in) {
  String s = in;
  // general replacements
  s.replace("Packets per second", "Speed");
  s.replace("packets per second", "spd");
  s.replace("pkt/s", "p/s");
  s.replace("Scanning for APs", "Scan APs");
  s.replace("Scanning  for APs", "Scan APs");
  s.replace("Scanning", "Scan");
  s.replace("advertisement", "adv");
  s.replace("advertise", "adv");
  s.replace("Advertisement", "adv");
  s.replace("Advertise", "adv");
  s.replace("AP BSSID", "BSSID");
  s.replace("Current Minigotchi Stats", "Stats");
  s.replace("Channel", "Ch");
  s.replace("channel", "ch");
  s.replace("Initializing", "Init");
  s.replace("Starting", "Start");
  s.replace("Initialized", "Inited");
  s.replace("AP SSID", "SSID");
  s.replace("AP Encryption", "Encrypt");
  s.replace("AP RSSI", "RSSI");
  s.replace("AP Channel", "Ch");
  s.replace("Pwnagotchi", "Pwn");
  s.replace("pwnagotchi", "pwn");
  // trim long words
  if (s.length() > 40) s = s.substring(0, 40);
  return s;
}

/** developer note:
 *
 * ssd1305 handling is a lot more different than ssd1306,
 * the screen height is half the expected ssd1306 size.
 *
 * source fork:
 * https://github.com/dkyazzentwatwa/minigotchi-ssd1305-neopixel/blob/main/minigotchi/display.cpp
 *
 */

/**
 * Updates the face ONLY
 * @param face Face to use
 */

void Display::requestFullRefresh() {
    wp_force_full_refresh = true;
}

void Display::updateDisplay(String face) {
#if disp && HELTEC_WP_V1_2
  if (wp_display == nullptr) return;
  wp_render_og(wp_display, face, wp_last_text);
  return;
#endif
#if disp
  // ensure face is also abbreviated
  face = abbreviateText(face);
  Display::updateDisplay(face, "");
#endif
}

/**
 * Updates the display with both face and text
 * @param face Face to use
 * @param text Additional text under the face
 */
void Display::updateDisplay(String face, String text) {
#if disp && HELTEC_WP_V1_2
  if (wp_display == nullptr) return;
  wp_render_og(wp_display, face, text);
  return;
#endif
#if disp
  if (Config::display) {
    // abbreviate to save screen space
    text = abbreviateText(text);
    face = abbreviateText(face);
    if (Config::screen == "SSD1306" || Config::screen == "WEMOS_OLED_SHIELD") {
#if SSD1306 || WEMOS_OLED_SHIELD
      if (ssd1306_adafruit_display != nullptr) {
        ssd1306_adafruit_display->setCursor(0, 0);
        delay(5);
        ssd1306_adafruit_display->setTextSize(2);
        delay(5);
        ssd1306_adafruit_display->clearDisplay();
        delay(5);
        ssd1306_adafruit_display->println(face);
        delay(5);
        ssd1306_adafruit_display->setCursor(0, 20);
        delay(5);
        ssd1306_adafruit_display->setTextSize(1);
        delay(5);
        ssd1306_adafruit_display->println(text);
        delay(5);
        ssd1306_adafruit_display->display();
        delay(5);
      }
#endif
    } else if (Config::screen == "SSD1305") {
#if SSD1305
      if (ssd1305_adafruit_display != nullptr) {
        ssd1305_adafruit_display->setCursor(32, 0);
        delay(5);
        ssd1305_adafruit_display->setTextSize(2);
        delay(5);
        ssd1305_adafruit_display->clearDisplay();
        delay(5);
        ssd1305_adafruit_display->println(face);
        delay(5);
        ssd1305_adafruit_display->setCursor(0, 15);
        delay(5);
        ssd1305_adafruit_display->setTextSize(1);
        delay(5);
        ssd1305_adafruit_display->println(text);
        delay(5);
        ssd1305_adafruit_display->display();
        delay(5);
      }
#endif
    } else if (Config::screen == "IDEASPARK_SSD1306") {
#if IDEASPARK_SSD1306
      if (ssd1306_ideaspark_display != nullptr) {
        ssd1306_ideaspark_display->clearBuffer();
        delay(5);
        ssd1306_ideaspark_display->setDrawColor(2);
        delay(5);
        ssd1306_ideaspark_display->setFont(u8g2_font_10x20_tr);
        delay(5);
        ssd1306_ideaspark_display->drawStr(0, 15, face.c_str());
        delay(5);
        ssd1306_ideaspark_display->setDrawColor(1);
        delay(5);
        ssd1306_ideaspark_display->setFont(u8g2_font_6x10_tr);
        delay(5);
        Display::printU8G2Data(0, 32, text.c_str());
        delay(5);
        ssd1306_ideaspark_display->sendBuffer();
        delay(5);
      }
#endif
    } else if (Config::screen == "SH1106") {
#if SH1106
      sh1106_adafruit_display->clearBuffer();
      delay(5);
      sh1106_adafruit_display->setDrawColor(2);
      delay(5);
      sh1106_adafruit_display->setFont(u8g2_font_10x20_tr);
      delay(5);
      sh1106_adafruit_display->drawStr(0, 15, face.c_str());
      delay(5);
      sh1106_adafruit_display->setDrawColor(1);
      delay(5);
      sh1106_adafruit_display->setFont(u8g2_font_6x10_tr);
      delay(5);
      Display::printU8G2Data(0, 32, text.c_str());
      delay(5);
      sh1106_adafruit_display->sendBuffer();
      delay(5);
#endif
    } else if (Config::screen == "ESP32_C3_OLED") {
#if ESP32_C3_OLED
      if (ssd1306_esp32_c3_display != nullptr) {
        ssd1306_esp32_c3_display->clearBuffer();
        delay(5);
        ssd1306_esp32_c3_display->setDrawColor(2);
        delay(5);
        ssd1306_esp32_c3_display->setFont(u8g2_font_6x10_tr);
        delay(5);
        ssd1306_esp32_c3_display->drawStr(ESP32_C3_OLED_FACE_XOFFSET + 20,
                                          ESP32_C3_OLED_FACE_YOFFSET + 20,
                                          face.c_str());
        delay(5);
        ssd1306_esp32_c3_display->setDrawColor(1);
        delay(5);
        ssd1306_esp32_c3_display->setFont(u8g2_font_4x6_tr);
        delay(5);
        Display::printU8G2Data(ESP32_C3_OLED_TEXT_XOFFSET,
                               ESP32_C3_OLED_TEXT_YOFFSET + 10,
                               text.c_str());
        delay(5);
        ssd1306_esp32_c3_display->sendBuffer();
      }
#endif
    } else if (Config::screen == "M5STICKCP" ||
               Config::screen == "M5STICKCP2" ||
               Config::screen == "M5CARDPUTER") {
#if M5STICKCP || M5STICKCP2 || M5CARDPUTER
      bool faceChanged = (face != Display::storedFace);
      bool textChanged = (text != Display::storedText);

      if (faceChanged) {
        tft.fillRect(0, 0, tft.width(), 50, TFT_BLACK); // Clear face area
        delay(5);
        tft.setTextColor(TFT_WHITE); // Set text color to white
        delay(5);
        tft.setCursor(0, 0); // Set cursor to start position
        delay(5);
        tft.setTextSize(6); // Set text size for face
        delay(5);
        tft.println(face); // Print face
        delay(5);
        Display::storedFace = face; // Store the new face
      }

      if (textChanged) {
        tft.fillRect(0, 50, tft.width(), tft.height() - 50,
                     TFT_BLACK); // Clear text area
        delay(5);
        tft.setTextColor(TFT_WHITE); // Set text color to white
        delay(5);
        tft.setCursor(0, 50); // Set cursor to start position
        delay(5);
        tft.setTextSize(2); // Set text size for text
        delay(5);
        tft.println(text); // Print text
        delay(5);
        Display::storedText = text; // Store the new text
      }
#endif
    } else if (Config::screen == "CYD" || Config::screen == "T_DISPLAY_S3") {
#if CYD || T_DISPLAY_S3
      if (tft_display != nullptr) {
        bool faceChanged = (face != Display::storedFace);
        bool textChanged = (text != Display::storedText);

        if (faceChanged) {
          int faceHeight = (Config::screen == "CYD") ? 40 : 50;
          tft.fillRect(0, 0, tft.width(), faceHeight, TFT_BLACK);
          tft.setCursor(0, 5);
          tft.setTextSize((Config::screen == "CYD") ? 4 : 6);
          tft.setTextColor(TFT_VIOLET);
          tft.println(face);
          Display::storedFace = face;
        }

        if (textChanged) {
          int textY = (Config::screen == "CYD") ? 40 : 50;
          tft.fillRect(0, textY, tft.width(), tft.height() - textY, TFT_BLACK);
          tft.setCursor(0, textY);
          tft.setTextSize((Config::screen == "CYD") ? 1 : 2);
          tft.setTextColor(TFT_GREEN);
          tft.println(text);
          Display::storedText = text;
        }
      }
#endif
    } else if (Config::screen == "M5ATOMS3" || Config::screen == "M5ATOMSR3") {
#if M5ATOMS3 || M5ATOMSR3
      // this display is so small that it can only fit the face!
      bool faceChanged = (face != Display::storedFace);

      if (faceChanged) {
        M5.Display.clear();
        M5.Display.setCursor(4, (M5.Display.height() - 16) / 2);
        M5.Display.println(face);
        Display::storedFace = face;
      }
#endif
    }
  }
#endif
}

// If using the U8G2 library, it does not handle wrapping if text is too long to
// fit on the screen So will print text for screens using that library via this
// method to handle line-breaking

/**
 * Handles U8G2 screen formatting.
 * This will only be used if the UG82 related screens are used and applied
 * within the config
 * @param x X value to print data
 * @param y Y value to print data
 * @param data Text to print
 */
void Display::printU8G2Data(int x, int y, const char *data) {
#if disp
  if (Config::screen == "IDEASPARK_SSD1306") {
#if IDEASPARK_SSD1306
    auto *screen = static_cast<U8G2_SSD1306_128X64_NONAME_F_SW_I2C *>(
        ssd1306_ideaspark_display);

    int numCharPerLine = screen->getWidth() / screen->getMaxCharWidth();
    if (strlen(data) <= numCharPerLine &&
        screen->getStrWidth(data) <=
            screen->getWidth() - screen->getMaxCharWidth()) {
      screen->drawStr(x, y, data);
    } else {
      int lineNum = 0;
      char buf[numCharPerLine + 1];
      memset(buf, 0, sizeof(buf));
      for (int i = 0; i < strlen(data); ++i) {
        if (data[i] != '\n') {
          buf[strlen(buf)] = data[i];
        }
        if (data[i] == '\n' || strlen(buf) == numCharPerLine ||
            i == strlen(data) - 1 ||
            screen->getStrWidth(buf) >=
                screen->getWidth() - screen->getMaxCharWidth()) {
          buf[strlen(buf)] = '\0';
          screen->drawStr(x, y + (screen->getMaxCharHeight() * lineNum++) + 1,
                          buf);
          memset(buf, 0, sizeof(buf));
        }
      }
    }
#endif
  } else if (Config::screen == "SH1106") {
#if SH1106
    auto *screen = static_cast<U8G2_SH1106_128X64_NONAME_F_SW_I2C *>(
        sh1106_adafruit_display);

    int numCharPerLine = screen->getWidth() / screen->getMaxCharWidth();
    if (strlen(data) <= numCharPerLine &&
        screen->getStrWidth(data) <=
            screen->getWidth() - screen->getMaxCharWidth()) {
      screen->drawStr(x, y, data);
    } else {
      int lineNum = 0;
      char buf[numCharPerLine + 1];
      memset(buf, 0, sizeof(buf));
      for (int i = 0; i < strlen(data); ++i) {
        if (data[i] != '\n') {
          buf[strlen(buf)] = data[i];
        }
        if (data[i] == '\n' || strlen(buf) == numCharPerLine ||
            i == strlen(data) - 1 ||
            screen->getStrWidth(buf) >=
                screen->getWidth() - screen->getMaxCharWidth()) {
          buf[strlen(buf)] = '\0';
          screen->drawStr(x, y + (screen->getMaxCharHeight() * lineNum++) + 1,
                          buf);
          memset(buf, 0, sizeof(buf));
        }
      }
    }
#endif
  } else if (Config::screen == "ESP32_C3_OLED") {
#if ESP32_C3_OLED
    auto *screen = static_cast<U8G2_SSD1306_128X64_NONAME_F_HW_I2C *>(
        ssd1306_esp32_c3_display);

    if (screen != nullptr) {
      // Use pixel-based wrapping with a larger right margin to prevent edge cutoff.
      int rightMargin = 20;
      int availableWidth = screen->getWidth() - x - rightMargin;
      int lineNum = 0;
      int lineHeight = screen->getMaxCharHeight();
      int baseY = y + lineHeight; // drawStr expects baseline y

      // Build lines incrementally and emit when they exceed available width
      // or when a newline is encountered. Try to break on spaces when possible.
      String cur = "";
      size_t len = strlen(data);
      for (size_t i = 0; i <= len; ++i) {
        char ch = data[i];

        // handle explicit newline or end-of-string
        if (ch == '\0' || ch == '\n') {
          if (cur.length() > 0) {
            int drawY = baseY + (lineNum * lineHeight);
            if (drawY <= screen->getHeight()) {
              screen->drawStr(x, drawY, cur.c_str());
              lineNum++;
            }
            cur = "";
          }
          if (ch == '\0') break;
          continue;
        }

        // attempt to append char and measure
        String trial = cur + ch;
        if (screen->getStrWidth(trial.c_str()) <= availableWidth) {
          cur = trial;
          continue;
        }

        // would overflow: attempt word-wrap by finding last space in cur
        int lastSpace = cur.lastIndexOf(' ');
        if (lastSpace >= 0) {
          String out = cur.substring(0, lastSpace);
          int drawY = baseY + (lineNum * lineHeight);
          if (drawY <= screen->getHeight()) {
            screen->drawStr(x, drawY, out.c_str());
            lineNum++;
          }
          // remainder becomes everything after the space plus current char
          String remainder = cur.substring(lastSpace + 1) + ch;
          cur = remainder;
        } else {
          // no space to break on; force break at current cur
          if (cur.length() > 0) {
            int drawY = baseY + (lineNum * lineHeight);
            if (drawY <= screen->getHeight()) {
              screen->drawStr(x, drawY, cur.c_str());
              lineNum++;
            }
          }
          // start new line with the overflowing character
          cur = String(ch);
          // if single character is already too wide, still print it to avoid loop
          if (screen->getStrWidth(cur.c_str()) > availableWidth) {
            int drawY = baseY + (lineNum * lineHeight);
            if (drawY <= screen->getHeight()) {
              screen->drawStr(x, drawY, cur.c_str());
              lineNum++;
            }
            cur = "";
          }
        }
      }

      // leftover
      if (cur.length() > 0) {
        int drawY = baseY + (lineNum * lineHeight);
        if (drawY <= screen->getHeight()) {
          screen->drawStr(x, drawY, cur.c_str());
        }
      }
    }
#endif
  }
#endif
}

/**
 * Queues a display update message for memory safety
 */
void Display::queueDisplayUpdate(const String mood, const String text) {
  DisplayMessage msg;
  msg.mood = mood;
  msg.text = text;
  msg.pending = true;

  displayQueue.push(msg);
}

/**
 * Checks for display updates in the queue
 */
void Display::displayCheck() {
  if (!showingMsg && !displayQueue.empty()) {
    currentMsg = displayQueue.front();
    displayQueue.pop();
    updateDisplay(currentMsg.mood, currentMsg.text);
    currentMsg.pending = false;
    showingMsg = true;

    // stop triggering watchdog because it goes batshit crazy
    lastUpdate = millis();
  }

  // non blocking way of keeping things up on screen during a callback
  if (showingMsg && millis() - lastUpdate > delayTime) {
    // keep it on screen
    showingMsg = false;
  }
}

bool Display::isQueueEmpty() { return displayQueue.empty(); }

bool Display::isShowingMsg() { return showingMsg; }

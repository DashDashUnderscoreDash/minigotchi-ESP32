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
 * webui.cpp: handles creation of network and webUI
 */

#include "webui.h"
#include "logger.h"
#include "display.h"
#include <Update.h>

bool WebUI::running = false;

// create instances of functions here
DNSServer dnsServer;
AsyncWebServer server(80);

/**
 * Gets first instance of mood class
 */
Mood &WebUI::mood = Mood::getInstance();

// oh the memories this brings, not very good.
const char WebUI::html[] = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <title>Mingotchi Captive Portal</title>
  <style>
      p, b {
          font-family: Arial, Helvetica, sans-serif;
          color: white;
      }
      h1, h2 {
          font-family: Arial, Helvetica, sans-serif;
      }
      html {
          background-color: #C0C0C0;
      }
      footer {
          text-align: center;
          font-size: 10px;
          font-family: Arial, Helvetica, sans-serif;
          margin: 7px;
      }
      .big {
          background-color: #363636;
          border-radius: 16px;
          width: 65%;
          padding: 80px;
          margin: 0 auto;
      }
      .textbox {
          display: block;
          margin: 20px auto;
          padding: 10px;
          width: 60%;
          color: #fff;
          text-align: center;
          border-radius: 16px;
      }
      .title {
          color: #fff;
          padding: 10px;
          text-align: center;
          margin: 0px auto;
          border-radius: 16px;
          width: 60%
      }
      .log-container {
          width: 60%;
          height: 500px;
          border-radius: 16px;
          margin: 20px auto;
          padding: 10px;
          border-color: white;
          border-width: 5px;
          border-style: solid;
          overflow:auto
      }
  </style>
</head>
<body>
  <div class="big">
    <h1 class="title">Welcome to the Captive Portal for the Minigotchi!</h1>
    <div class="textbox">
      <p>This must be done on the first boot to ensure that the Minigotchi runs correctly!</p>
    </div>
    <div class="textbox">
        <h2>Config.cpp configuration</h2>
        <p>Edit the following values here online then set <i>Config::configured</i> to <i>true</i></p>
        <p></p>
        <p>For now, the only value you can edit besides the boolean mentioned above is your whitelist</p>
        <p>Input the SSIDs like this(10 max): <i>SSID1,SSID2,SSID3</i></p>
        <form action="/get">
            Config::whitelist <input type="text" name="whitelist">
            <input type="submit" value="Submit">
        <p>Make sure to type <i>true</i> in this box when you're done!</p>
        </form><br>
            <form action="/get">
            Config::configured <input type="text" name="config">
            <input type="submit" value="Submit">
        </form><br>
    </div>
  </div>
  <footer>Made by <a href="https://github.com/dj1ch">@dj1ch</a></footer>
</body>
</html>
)rawliteral";

// OTA firmware upload page (served at /update)
const char WebUI::updateHtml[] = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <title>Minigotchi OTA</title>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <style>
    body { font-family: Arial, Helvetica, sans-serif; background:#C0C0C0; }
    .box { background:#363636; color:#fff; border-radius:16px; width:70%;
           max-width:480px; margin:40px auto; padding:30px; text-align:center; }
    input[type=file] { margin:16px 0; color:#fff; }
    input[type=submit] { padding:10px 24px; border-radius:12px; border:0;
                         background:#fff; font-weight:bold; cursor:pointer; }
    #bar { width:100%; background:#555; border-radius:10px; margin-top:20px; display:none; }
    #fill { width:0%; height:18px; background:#4caf50; border-radius:10px; }
    small { color:#bbb; }
  </style>
</head>
<body>
  <div class="box">
    <h2>Minigotchi Firmware Update</h2>
    <p>Upload <b>minigotchi-ESP32.ino.bin</b> (the <i>app</i> image).<br>
       <small>Do NOT upload the merged .bin here &mdash; that one is only for USB flashing.</small></p>
    <form id="f" method="POST" action="/update" enctype="multipart/form-data">
      <input type="file" name="firmware" accept=".bin"><br>
      <input type="submit" value="Flash">
    </form>
    <div id="bar"><div id="fill"></div></div>
    <p id="status"></p>
  </div>
  <script>
    const f = document.getElementById('f');
    f.addEventListener('submit', function(e){
      e.preventDefault();
      const data = new FormData(f);
      const xhr = new XMLHttpRequest();
      document.getElementById('bar').style.display = 'block';
      xhr.upload.addEventListener('progress', function(ev){
        if (ev.lengthComputable){
          document.getElementById('fill').style.width = Math.round(ev.loaded/ev.total*100)+'%';
        }
      });
      xhr.addEventListener('load', function(){
        document.getElementById('status').innerHTML = xhr.responseText;
      });
      xhr.open('POST','/update');
      xhr.send(data);
    });
  </script>
</body>
</html>
)rawliteral";

// captive portal class, this isn't the main class though
class CaptivePortalHandler : public AsyncWebHandler {
public:
  CaptivePortalHandler() {}
  virtual ~CaptivePortalHandler() {}

  bool canHandle(AsyncWebServerRequest *request) {
    return request->url() == "/";
  }

  void handleRequest(AsyncWebServerRequest *request) {
    if (request->method() == HTTP_GET && request->url() == "/") {
      request->send(200, "text/html", WebUI::html);
    } else {
      request->send(200, "text/html", WebUI::html);
    }
  }
};

/**
 * Starts and constructs Web Server
 */
WebUI::WebUI() {
  Serial.println(mood.getIntense() + " Starting Web Server...");
  Display::updateDisplay(mood.getIntense(), "Starting Web Server...");

  WiFi.mode(WIFI_AP);
  WiFi.softAP(Config::ssid, Config::pass);

  setupServer();

  dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
  dnsServer.setTTL(300);
  dnsServer.start(53, "*", WiFi.softAPIP());

  server.begin();
  Serial.println(mood.getIntense() + " WebUI live at http://" + WiFi.softAPIP().toString());
  Display::updateDisplay(mood.getHappy(), "AP: 192.168.4.1");
  WebUI::running = true;

  while (running) {
    dnsServer.processNextRequest();
  }
}

WebUI::~WebUI() {
  // debugging
  Serial.println("WebUI Destructor called");

  // nah fuck it
  dnsServer.stop();
  server.end();
  WiFi.softAPdisconnect(true);

  running = false;
}

/**
 * Sets up Web Server
 */
void WebUI::setupServer() {
  server.addHandler(new CaptivePortalHandler()).setFilter(ON_AP_FILTER);

  // handle whitelist
  server.on("/get", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("whitelist")) {
      String newWhitelist = request->getParam("whitelist")->value();
      updateWhitelist(newWhitelist);
      request->send(200, "text/html",
                    mood.getHappy() + " Whitelist updated successfully!<br><a "
                                      "href=\"/\">Return to Home Page</a>");
    } else if (request->hasParam("config")) {
      String configValue = request->getParam("config")->value();
      Config::configured = (configValue == "true");
      Config::saveConfig();
      // Serial.println("Config check: " + String(Config::configured ? "true" :
      // "false"));
      request->send(200, "text/html",
                    mood.getHappy() +
                        " Configuration updated! You may exit this tab and "
                        "disconnect from the Wifi AP.<br>");
    } else {
      request->send(200, "text/html",
                    mood.getBroken() + " No <b>valid</b> input received.<br><a "
                                       "href=\"/\">Return to Home Page</a>");
    }
  });

  server.on("/logs", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (LittleFS.exists(Logger::getLogPath())) {
      request->send(LittleFS, Logger::getLogPath(), "text/csv", true);
    } else {
      request->send(404, "text/plain", "No log file found.");
    }
  });

  server.on("/clear", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (Logger::clearLogs()) {
      request->send(200, "text/html", mood.getHappy() + " Logs cleared!<br><a href=\"/\">Return to Home Page</a>");
    } else {
      request->send(500, "text/plain", "Failed to clear logs.");
    }
  });

  // --- OTA firmware update ---
  // GET: show the upload page
  server.on("/update", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(200, "text/html", WebUI::updateHtml);
  });

  // POST: receive the uploaded app image and write it to the inactive OTA slot
  server.on(
      "/update", HTTP_POST,
      [](AsyncWebServerRequest *request) {
        bool ok = !Update.hasError();
        AsyncWebServerResponse *resp = request->beginResponse(
            200, "text/html",
            ok ? "<b>Update OK.</b> Rebooting..."
               : "<b>Update FAILED.</b> <a href=\"/update\">try again</a>");
        resp->addHeader("Connection", "close");
        request->send(resp);
        if (ok) {
          delay(1000);
          ESP.restart();
        }
      },
      [](AsyncWebServerRequest *request, String filename, size_t index,
         uint8_t *data, size_t len, bool final) {
        if (index == 0) {
          Serial.printf("[OTA] start: %s\n", filename.c_str());
          Display::requestFullRefresh();
          Display::updateDisplay("(o_o)", "Updating... do not unplug");
          if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
            Update.printError(Serial);
          }
        }
        if (len && Update.write(data, len) != len) {
          Update.printError(Serial);
        }
        if (final) {
          if (Update.end(true)) {
            Serial.printf("[OTA] done: %u bytes\n", (unsigned)(index + len));
          } else {
            Update.printError(Serial);
          }
        }
      });

  server.onNotFound([&](AsyncWebServerRequest *request) {
    request->send(200, "text/html", html);
  });
}

/**
 * Double-tap entry point. Assumes the caller has already left promiscuous
 * mode. Brings up the AP + web server (captive portal + /update), shows the
 * update screen on the e-ink, and serves until an OTA upload reboots us.
 */
void WebUI::startUpdateMode() {
  Serial.println(mood.getIntense() + " Entering OTA update mode...");

  WiFi.mode(WIFI_AP);
  WiFi.softAP(Config::ssid, Config::pass);
  IPAddress ip = WiFi.softAPIP();

  setupServer();

  dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
  dnsServer.setTTL(300);
  dnsServer.start(53, "*", ip);

  server.begin();
  WebUI::running = true;

  Serial.println(mood.getHappy() + " OTA AP up. Join '" + String(Config::ssid) +
                 "' then open http://" + ip.toString() + "/update");
  Display::requestFullRefresh();
  Display::updateDisplay("(^o^)", "UPDATE MODE  wifi:" + String(Config::ssid) +
                                      "  " + ip.toString() + "/update");

  // AsyncTCP serves the upload on its own task; we just keep DNS alive.
  while (WebUI::running) {
    dnsServer.processNextRequest();
    delay(5);
  }
}

/**
 * Update the whitelist with the new values
 * @param newWhiteList new whitelist to use
 */
void WebUI::updateWhitelist(String newWhitelist) {
  Config::whitelist.clear(); // clear existing values
  int start = 0;
  int end = newWhitelist.indexOf(',');

  while (end != -1) {
    Config::whitelist.push_back(newWhitelist.substring(start, end).c_str());
    start = end + 1;
    end = newWhitelist.indexOf(',', start);
  }

  // add last element after last comma
  Config::whitelist.push_back(newWhitelist.substring(start).c_str());
}

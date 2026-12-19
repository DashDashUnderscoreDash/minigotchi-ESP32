#include "logger.h"

static const char *LOG_FILE = "/detections.csv";
static const size_t FLUSH_THRESHOLD = 25;
static const unsigned long FLUSH_INTERVAL_MS = 60000;

static std::vector<String> ramBuffer;
static unsigned long lastFlushMs = 0;

static String formatCsvLine(unsigned long ts, const String &type, const String &details, int rssi) {
  String line = String(ts) + "," + type + ",\"" + details + "\"," + String(rssi);
  return line;
}

bool Logger::init() {
  if (!LittleFS.begin(true)) {
    return false;
  }
  if (!LittleFS.exists(LOG_FILE)) {
    File f = LittleFS.open(LOG_FILE, "w");
    if (!f) return false;
    f.println("uptime_ms,type,details,rssi");
    f.close();
  }
  ramBuffer.reserve(FLUSH_THRESHOLD);
  lastFlushMs = millis();
  return true;
}

void Logger::logDetection(const String &type, const String &details, int rssi) {
  ramBuffer.push_back(formatCsvLine(millis(), type, details, rssi));
  if (ramBuffer.size() >= FLUSH_THRESHOLD || (millis() - lastFlushMs >= FLUSH_INTERVAL_MS)) {
    flush();
  }
}

void Logger::flush() {
  if (ramBuffer.empty()) {
    lastFlushMs = millis();
    return;
  }
  File f = LittleFS.open(LOG_FILE, "a");
  if (!f) return;
  for (const auto &line : ramBuffer) {
    f.println(line);
  }
  f.close();
  ramBuffer.clear();
  lastFlushMs = millis();
}

void Logger::tick() {
  if (!ramBuffer.empty() && (millis() - lastFlushMs >= FLUSH_INTERVAL_MS)) {
    flush();
  }
}

size_t Logger::getBufferedCount() {
  return ramBuffer.size();
}

String Logger::getLogPath() {
  return String(LOG_FILE);
}

bool Logger::clearLogs() {
  ramBuffer.clear();
  if (LittleFS.exists(LOG_FILE)) {
    LittleFS.remove(LOG_FILE);
  }
  File f = LittleFS.open(LOG_FILE, "w");
  if (!f) return false;
  f.println("uptime_ms,type,details,rssi");
  f.close();
  lastFlushMs = millis();
  return true;
}

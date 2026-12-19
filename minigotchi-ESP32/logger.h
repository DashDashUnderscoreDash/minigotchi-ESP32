#ifndef LOGGER_H
#define LOGGER_H

#include <Arduino.h>
#include <LittleFS.h>
#include <vector>

class Logger {
  public:
    static bool init();
    static void logDetection(const String &type, const String &details, int rssi = 0);
    static void flush();
    static void tick();
    static size_t getBufferedCount();
    static String getLogPath();
    static bool clearLogs();
};

#endif

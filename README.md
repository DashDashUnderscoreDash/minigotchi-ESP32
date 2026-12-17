# Minigotchi-ESP32 on Heltec Wireless Paper V1.2

![Minigotchi Wireless Paper Preview](images/minigotchi-wp-preview.gif)

Working setup for running `minigotchi-ESP32` on the **Heltec Wireless Paper V1.2** (`E0213A367` 2.13" E-Ink panel, ESP32-S3, SX1262 LoRa, CP2102 USB-to-UART) compiled in **GitHub Codespaces** and flashed from an **Android phone** without local PC drivers or admin rights.

## Hardware & Build Info
- **Board:** Heltec Wireless Paper V1.2 (ESP32-S3, 8 MB Flash)
- **Display:** `E0213A367` 2.13" E-Ink (250x122 usable, black/white) via `heltec-eink-modules` by `todd-herbert`
- **USB Bridge:** Silicon Labs CP2102
- **ESP32 Arduino Core:** `2.0.17`
- **Partition Scheme:** `default_8MB` with `FlashSize=8M` (dual ~3 MB app slots for OTA + 1.5 MB LittleFS)
- **Build Flags:** `-DWIRELESS_PAPER` (C++), `-z muldefs` (linker)
- **Modified / Added Files:** `config.h`, `config.cpp`, `display.h`, `display.cpp`, `logger.h`, `logger.cpp`, `webui.cpp`, `minigotchi-ESP32.ino`

## Features Added
- **OG Pwnagotchi E-Ink Layout:** Crisp landscape layout with `fastmodeOn()` partial refreshes and a 15-second refresh cooldown (`WP_REFRESH_COOLDOWN_MS`) to minimize flicker and screen wear.
- **RAM-First Detection Logging (`logger.h` / `logger.cpp`):** Buffers detections in RAM while scanning and batch-flushes to LittleFS (`/detections.csv`) every **25 entries** or **60 seconds**.
- **WebUI Log Routes:** Added `/logs` (view/download `/detections.csv`) and `/clear` (wipe RAM buffer and reset CSV) on the local WebUI (`192.168.4.1`).
- **Software Off Button (Deep Sleep):** Hold the **`PRG` button (GPIO 0)** for **2 seconds** to flush any remaining RAM logs to LittleFS, display a sleepy face on the e-ink screen, and enter Deep Sleep. Press `PRG` again to wake.
- **Dual-Slot 8MB OTA Ready:** Uses `default_8MB` so future firmware updates can be pushed over the air.

## 1. Prerequisites (GitHub Codespaces)
Install the required display library into your Arduino libraries folder:
```bash
git clone https://github.com/todd-herbert/heltec-eink-modules.git ~/Arduino/libraries/heltec-eink-modules
```

## 2. Build Command (`arduino-cli`)
```bash
cd /workspaces/minigotchi-ESP32 && \
./bin/arduino-cli compile \
  --fqbn esp32:esp32:esp32s3:FlashSize=8M,PartitionScheme=default_8MB \
  --build-property "compiler.cpp.extra_flags=-DWIRELESS_PAPER" \
  --build-property "compiler.c.elf.extra_flags=-z muldefs" \
  minigotchi-ESP32
```
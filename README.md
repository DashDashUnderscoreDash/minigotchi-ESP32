# Minigotchi-ESP32 on Heltec Wireless Paper V1.2

Working setup for running `minigotchi-ESP32` on the **Heltec Wireless Paper V1.2** (`E0213A367` 2.13" E-Ink panel, ESP32-S3, SX1262 LoRa, CP2102 USB-to-UART) compiled in **GitHub Codespaces** and flashed from an **Android phone** without local PC drivers or admin rights.

## Hardware & Build Info
- **Board:** Heltec Wireless Paper V1.2 (ESP32-S3)
- **Display:** `E0213A367` 2.13" E-Ink (250×122 usable, black/white) via `heltec-eink-modules` by `todd-herbert`
- **USB Bridge:** Silicon Labs CP2102
- **ESP32 Arduino Core:** `2.0.17`
- **Partition Scheme:** `huge_app`
- **Build Flags:** `-DWIRELESS_PAPER` (C++), `-z muldefs` (linker)
- **Modified Files:** `config.h`, `config.cpp`, `display.h`, `display.cpp`

## 1. Prerequisites (GitHub Codespaces)
Install the required display library into your Arduino libraries folder:
```bash
git clone [https://github.com/todd-herbert/heltec-eink-modules.git](https://github.com/todd-herbert/heltec-eink-modules.git) ~/Arduino/libraries/heltec-eink-modules

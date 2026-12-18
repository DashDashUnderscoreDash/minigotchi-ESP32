# Minigotchi — Heltec Wireless Paper V1.2 (Pwnachu UI)

Custom Pwnachu-inspired 250×122 e-ink firmware build for the **Heltec Wireless Paper V1.2** (ESP32-S3, 8 MB flash), featuring an inverted `16×16` triangle-and-dash brand mark, NVS-persisted progression, weighted speech bubbles, and `PRG` button deep-sleep/refresh controls.

## Preview

<!-- Place the case-matched standalone cutout image in your repo (e.g. assets/pwnachu-case.png) -->
![Pwnachu Wireless Paper V1.2 in 3D-printed case]([assets/pwnachu-case.png](https://github.com/DashDashUnderscoreDash/minigotchi-ESP32/blob/main/images/pwnachu-case.png))

## Hardware & Enclosure

- **MCU & Display:** Heltec Wireless Paper V1.2 (ESP32-S3, 250×122 monochrome e-ink panel, 8 MB flash)
- **Case:** [Case for Heltec LoRa Paper ESP32 on MakerWorld](https://makerworld.com/en/models/793466-case-for-heltec-lora-paper-esp32#profileId-732249)
- **Antenna:** Short 90-degree bent SMA antenna
- **Battery Readout:** Displays `BAT --%` placeholder above `AUTO` until the board's exact ADC/sense divider pin is verified and calibrated

## Controls & Refresh Cadence

- **Single-tap `PRG` (GPIO0, ~50 ms–1500 ms while awake):** Requests an immediate full e-ink refresh (`Display::requestFullRefresh()`)
- **Hold `PRG` for 2 seconds:** Increments NVS sleep tracking, renders the `(-.-)` face with a `ZZZ` speech bubble, and enters `esp_deep_sleep_start()` (tap `PRG` to wake)
- **Scheduled full refresh:** Every 5 minutes to reduce ghosting, with event/speech-bubble updates aligned to refresh ticks

## Firmware Layout

- `minigotchi-ESP32/pwnachu_ui.h` — `16×16` `PROGMEM` triangle-and-dash logo (`kDashTriangleLogo16x16`), mood/ASCII face mapping, NVS `Preferences` state (`pwnachu` namespace: `lv`, `exp`, `sleeps`, `peak_ap`), EXP curve, and speech-bubble pools
- `minigotchi-ESP32/display.h` & `minigotchi-ESP32/display.cpp` — Full-refresh hook, logo rendering, `BAT --%` placeholder, and 250×122 layout integration
- `minigotchi-ESP32/minigotchi-ESP32.ino` — `PRG` short-tap full refresh and 2-second hold `ZZZ` deep-sleep flow

## Build & Merge (ESP32-S3, 8 MB)

```bash
cd /workspaces/minigotchi-ESP32 && \
./bin/arduino-cli compile \
  --fqbn esp32:esp32:esp32s3:FlashSize=8M,PartitionScheme=default_8MB \
  --build-property "compiler.cpp.extra_flags=-DWIRELESS_PAPER" \
  --build-property "compiler.c.elf.extra_flags=-z muldefs" \
  --output-dir build_out \
  minigotchi-ESP32 && \
python3 -m esptool --chip esp32s3 merge-bin -o build_out/minigotchi-wp-v1.2-merged.bin \
  --flash-mode dio --flash-freq 80m --flash-size 8MB \
  0x0 build_out/minigotchi-ESP32.ino.bootloader.bin \
  0x8000 build_out/minigotchi-ESP32.ino.partitions.bin \
  0xe000 "$(find ~/.arduino15/packages/esp32/hardware/esp32 -maxdepth 1 -mindepth 1 -type d | head -n 1)/tools/partitions/boot_app0.bin" \
  0x10000 build_out/minigotchi-ESP32.ino.bin

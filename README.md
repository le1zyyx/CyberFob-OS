# CyberFob OS

Firmware for the Waveshare ESP32-S3-Touch-AMOLED-1.75C keychain device: round 466x466 AMOLED touch display, IMU, BLE, and audio. The same C + LVGL 9.5 UI runs on device firmware, a desktop simulator, and a web simulator.

## Hardware

- ESP32-S3, 8 MB PSRAM, 32 MB flash
- 1.75" AMOLED 466x466, CO5300 over QSPI
- CST9217 touch, QMI8658 accelerometer/gyroscope
- AXP2101 PMU (battery, PWR key, charge status)
- ES8311 speaker codec, ES7210 mics
- BLE (NimBLE), USB/JTAG

## Features

- **10 watchfaces** (horizontal swipe): Ultra, Matrix, Analog, Minimal, Sport, California (Roman and Arabic numerals), Rings (steps, battery, walking), Typograph, Modular (weather, battery, alarm), Solar (the sun over Kyiv, computed on the watch).
- **6 color themes:** Silence, Apple, Diagnostics, Ultra, Titanium, Matrix.
- **Tools:** calculator, flashlight, timer, stopwatch, alarms (days, snooze), password/PIN generator (4-24 characters, hardware random), noise meter, screen and sound, Quick QR.
- **Phone and computer over BLE:** iPhone notifications and calls, music control, camera shutter, remote with a touchpad and an air mouse.
- **Weather:** Kyiv from Open-Meteo, now and in 1, 3, 6 and 12 hours, with its age. The watch loads it over Wi-Fi about once an hour while you use it, and the exact time with it; Wi-Fi is off the rest of the time. To give it your network, press "Set up Wi-Fi" in Weather, scan the QR code with the phone and type the password there. It is kept only in the watch. The web panel can send the weather too.
- **12 games:** 2048, Minesweeper, Blocks, Snake, Simon, Flappy Orb, Pong, Tic-Tac-Toe, 4 in a Row, Reaction Duel, Yes/No, Magic 8-Ball. Best scores, pause and restart; Tic-Tac-Toe and 4 in a Row against the watch or a friend.
- **Power:** dims and sleeps when idle, wakes on touch, button or lift, light sleep while the screen is off. Shows charging, warns at 15% and 5%, and switches off before the battery is damaged.

Status and plan: [PROGRESS.md](PROGRESS.md).

## Flashing

Open `docs/index.html` in Chrome/Edge (or run `CyberFob-Windows.bat` / `CyberFob-Mac.command` / `CyberFob-Linux.sh`) and flash over Web Serial.

Local build:

```bash
source tools/idf-env.sh   # ESP-IDF 5.5 in ~/esp/esp-idf
cd firmware
idf.py build
idf.py -p /dev/cu.usbmodem* flash
```

Pack web flasher artifact:

```bash
./tools/release.sh
```

## Simulator

```bash
cmake -S sim -B build -G Ninja && cmake --build build
python3 sim/check.py        # needs Pillow
./build/fobsim --out out/frame.png --secs 1.5 --events "0.05:f4 0.3:oqr 0.6:p1"
```

Web simulator:

```bash
emcmake cmake -S sim -B build-web -G Ninja && cmake --build build-web
python3 sim/serve.py
```

## Structure

- `ui/` - portable UI (LVGL screens, themes, utilities, games).
- `firmware/main/` - ESP-IDF integration: display, touch, IMU, PMU, audio, BLE, debug.
- `sim/` - desktop `fobsim`, smoke checks, web simulator.
- `docs/` - web flasher and debug panel.
- `tools/` - release/debug/asset scripts.

## Author

le1zyyx - https://github.com/le1zyyx/CyberFob-OS

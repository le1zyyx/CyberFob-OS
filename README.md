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

- **5 watchfaces:** Cyberpunk, Matrix, Analog, Minimal, Sport (horizontal swipe).
- **8 color themes:** Silence, Instrument, Apple, Diagnostics, Ultra, Slate, Nothing, Matrix.
- **Launcher:** numbered app list with inertia and center focus.
- **Settings:** watchface, color theme, auto-sleep timeout (saved to NVS).
- **Utilities:** calculator, flashlight, timer/stopwatch/alarm, PIN/password generator (4-20 chars), step counter (10,000 daily goal, auto midnight reset), noise meter, screen/volume control, remote/camera/music/find-iPhone over BLE, Quick QR, weather.
- **BLE:** iPhone ANCS notifications and calls, media/camera control, computer HID remote, debug link.
- **12 games:** 2048, Minesweeper, Blocks, Snake, Simon, Flappy Orb, Pong, Tic-Tac-Toe, 4 in a Row, Reaction Duel, Yes/No, Magic 8-Ball.
- **Power:** idle dim/sleep on watchface, wake on button/lift/notification, active apps keep the screen on, light-sleep power management on firmware.

## Flashing

Open `docs/index.html` in Chrome/Edge (or run `CyberFob-Windows.bat` / `CyberFob-Mac.command` / `CyberFob-Linux.sh`) and flash over Web Serial.

Local build:

```bash
source ~/esp/esp-idf/export.sh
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
python3 sim/check.py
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

# CyberFob OS

Прошивка для брелка [Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://www.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.75C): круглой AMOLED-панели 466×466 с тачем, акселерометром, BLE и звуком. Один UI на C + LVGL 9.5 собирается для платы, десктопного симулятора и web-симулятора.

Firmware for the Waveshare ESP32-S3-Touch-AMOLED-1.75C keychain: round 466×466 AMOLED, touch, IMU, BLE, and audio. One C + LVGL 9.5 UI runs on the device, in the desktop simulator, and in the web simulator.

## Железо / Hardware

- ESP32-S3, 8 MB PSRAM, 32 MB flash
- 1.75" AMOLED 466×466, CO5300 over QSPI
- CST9217 touch, QMI8658 accelerometer/gyroscope
- AXP2101 PMU (battery, PWR key, charge status)
- ES8311 speaker codec, ES7210 mics
- BLE (NimBLE), USB/JTAG

## Что внутри / Features

- **5 циферблатов / 5 watchfaces:** Cyberpunk, Matrix, Analog, Minimal, Sport (свайп по горизонтали).
- **8 тем / 8 themes:** Тишина, Приборка, Apple, Диагностика, Ультра, Сланец, Nothing, Матрица.
- **Лаунчер / Launcher:** нумерованный список приложений с инерцией и фокусом на центре.
- **Система / Settings:** яркость, громкость/мут, таймаут сна, циферблат, тема, цель шагов, будильник, Bluetooth, уведомления. Настройки сохраняются в NVS.
- **Утилиты / Utilities:** калькулятор, фонарик, таймер/секундомер, генератор PIN/паролей (TRNG, 4–24), шагомер с автосбросом в 00:00 и рекордом, шумомер, виртуальное колесо (громкость/скролл), пульт/камера/музыка/«Найти iPhone» по BLE, бейдж, Quick QR.
- **BLE:** ANCS уведомления и звонки iPhone, управление медиа/камерой, HID-пульт для компьютера, связь с debug-страницей.
- **12 игр / 12 games:** 2048, Сапёр, Блоки, Змейка, Саймон, Орбита, Понг, Крестики-нолики, 4 в ряд, Дуэль реакции, Выбор ДА/НЕТ, Шар.
- **Питание / Power:** авто-яркость/сон на циферблате, пробуждение кнопкой/подъёмом/уведомлением, активные приложения держат экран.

## Прошивка / Flashing

Самый простой путь: открыть `docs/index.html` в Chrome/Edge (или запустить `CyberFob-Windows.bat` / `CyberFob-Mac.command` / `CyberFob-Linux.sh`) и прошить через Web Serial.

Easy path: open `docs/index.html` in Chrome/Edge (or run `CyberFob-Windows.bat` / `CyberFob-Mac.command` / `CyberFob-Linux.sh`) and flash over Web Serial.

Локально / Local:

```bash
source ~/esp/esp-idf/export.sh
cd firmware
idf.py build
idf.py -p /dev/cu.usbmodem* flash
```

Сборка артефакта для web-прошивки / Pack web flasher artifact:

```bash
./tools/release.sh
```

## Симулятор / Simulator

```bash
cmake -S sim -B build -G Ninja && cmake --build build
python3 sim/check.py
./build/fobsim --out out/frame.png --secs 1.5 --events "0.05:f4 0.3:oqr 0.6:p1"
```

Web-симулятор / Web simulator:

```bash
emcmake cmake -S sim -B build-web -G Ninja && cmake --build build-web
python3 sim/serve.py
```

## Структура / Structure

- `ui/` — переносимый UI (LVGL, экраны, темы, утилиты, игры).
- `firmware/main/` — ESP-IDF glue: дисплей, тач, IMU, PMU, аудио, BLE, debug.
- `sim/` — десктопный `fobsim`, smoke-проверки, web-симулятор.
- `docs/` — web-панель прошивки и debug.
- `tools/` — сборка релиза, debug-сервер, генераторы ассетов.

## Автор / Author

le1zyyx · https://github.com/le1zyyx/CyberFob-OS

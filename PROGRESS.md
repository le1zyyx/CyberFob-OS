# Progress

Work goes phase by phase. After each step: tick it here. After each phase: simulator checks, firmware build, commit, push, then a device test list.
`[x]` done, `[ ]` to do. "Device" means that only a test on the real watch can confirm it.

## Phase 0: Cleanup - done
- [x] Remove unused apps (jiggler, macro pad, bezel wheel, compass, level, badge, style list) and old identifiers
- [x] Advertise over Bluetooth as CyberFob
- [x] Web panels: remove buttons and fields of removed apps
- [x] ESP-IDF scripts work again after a system Python upgrade (`tools/idf-env.sh`)
- [x] README lists only what exists
- [ ] Device: pair the phone and the computer again (saved links to them were reset once)

## Phase 1: Charging - code done, waiting for the device test
Facts from the device log (2026-12-30, 892 one-minute rows, old firmware):
- Charging works: 33% to 94% in 2 h with the screen on, and it reaches 100%. The highest voltage seen is 4.10 V.
- Asleep it drains too fast: 94% to 0% in 8.7 h with the screen lit for under 4 min. That is about 55 mA if the cell holds 500 mAh.
- It runs down to 2.9 V: there is no low-battery shutdown.
- After that the gauge is wrong: 82% shown at 2.98 V, then falling to 23% while it charges.
- The reported "30-60 min of use" is not in this log yet.

- [x] Get the battery CSV and the serial log from the device
- [x] Find what keeps the chip awake with the screen off: the microphone half of the I2S was never stopped, so the chip never slept. It is stopped now (`main.c`, `i2s_release`)
- [x] Screen off: gyro off, panel in sleep mode, all tasks wake on one 50 ms grid, fewer flash writes and logs
- [x] Device: `pm` with the screen off shows both `i2s_driver` locks at 0, also after the noise meter (the USB lock stays while a cable is in)
- [x] Warnings at 15% and 5%; below 3.30 V for 10 s without USB: "Battery empty", save, switch off (`battery.c`, `charge.c`)
- [x] Battery percent: the gauge is held within 10% of what the voltage says (curve from the device log)
- [x] AXP2101 settings read from the device: 200 mA to 4.2 V, kept. Precharge and end-of-charge current were at the chip's default 125 mA, now 50 and 25 mA as in the board maker's example (1.2.1)
- Note: battery temperature does not limit charging (register 50 bit 4 is set at the factory, its sensor current is off). Left as it is.
- [x] Device: `pmu` shows 61=02 and 63=11 (read on 1.3.0; the board still ran 1.2.0 before that)
- [x] Device: a full charge ends (100%, 4166 mV, charger "done", 1.3.0)
- [x] Device: the button and a touch wake it without USB (tested on 1.2.0)
- [x] Log charger state, TS and VBUS (`pmu`, also at boot)
- [x] Show charging on the watchface, in the menu and on a charging screen
- [x] Lift-to-wake: a turn of the wrist wakes it, walking does not
- [x] Screen may sleep in every app (60 s to 10 min without a touch)
- [x] Device: a night asleep on 1.3.1: 94% to 78% in 13.5 h, 1.2% an hour (before: 94% to 0% in 8.7 h). 0.8% an hour at night, 2.3% in the afternoon: not explained yet
- [ ] Device: charge from low to full, then a battery log of a normal day

## Phase 2: Bugs and English - done in 1.3.0
- [x] Digits and symbols missing in the large fonts (calculator, timer, sliders, weather)
- [x] Calculator: C kills the display
- [x] Minesweeper: reveal stack overflow
- [x] Cyberpunk seconds frozen; theme change does not update the face; 00:00 after a theme change
- [x] Exit button covers titles and scores in all games
- [x] Alarm: rings only once a day after a change; leaves volume at 100%
- [x] Weather: no invented values before real data arrives
- [x] All UI and web panel text in simple English
- [x] Tests that catch each of these

## Exact time (1.3.1)
Facts: the 1.75C has no clock chip. The ESP32's own counter keeps the time over restarts; a full power-off loses it.
- [x] Time goes on over a restart: within 15 ms of network time after 4 restarts
- [x] Asleep: 23 ms behind after 10 minutes, so 1-2 s a night; the chip really slept 96% of the dark time (`clock` command: `slept`)
- [x] The alarm setting survives restarts (4 of 4)
- [x] Kyiv time zone, every hour of 2026-2036 checked against the system's time zone data
- [x] After a power-off the faces say "Time may be wrong" until the first sync
- [x] Sync from the iPhone: seen once, at the first connection; it never came back, see phase 6
- [x] A full night (1.3.1, 30-31 Dec): 6.5 s behind after 18 h, one iPhone sync at the start. The syncs must correct it
- [ ] Network time: Phase 8, through the same `clock_set()`

## Phase 3: Smoothness
Measured with `tools/bench.py`, 1.3.1 before the changes: face swipe 55 ms a frame (9 fps), opening an app 50-60 ms (worst 83-103),
menu scroll 12 ms (35 fps), Matrix face 44 ms, Analog 28 ms.
- [x] Measure first: the same swipes every time, `tools/bench.py`
- [x] Second core: two drawing threads, a full redraw takes 20-30% less (worst 83 -> 67 ms)
- [x] Screens and faces move as pictures sent straight to the panel (`ui/slide.c`): opening an app 7-21 ms (worst 38), face swipe 24 fps
- [ ] Touch in its own task, by interrupt; buttons light up when pressed: runs on the watch, needs a finger to judge
- [x] Settings are written to flash only when no finger is down and nothing moves
- [x] Matrix face: cheaper rain, the same picture; still 34 ms a frame
- [x] Menu scroll: 35-37 fps, as before
- [x] The watch silent on USB after a crash: the Mac kept a dead link, `tools/usb_reset.c` brings it back
Tried and dropped: drawing in strips in internal RAM (analog 28 -> 55 ms), LVGL's hot code in IRAM (does not fit).

## Phase 4: Daily apps - on the watch since 31 Dec
- [x] Shared keys, chips, sliders, number wheels and lists in `ui/controls.c`, all at least 48 px
- [x] Passwords: 4-24 long, letters / digits / symbols, the choice is remembered, hidden after 30 s; no history
- [x] Calculator: bigger keys, delete key, the waiting sign lights up, repeated "=", goes on where you left it
- [x] Flashlight: the panel at 100% whatever the setting, a cross to exit, drag left / right for light
- [x] Timer, Stopwatch and Alarms are three apps now: tabs at 48 px did not fit a round screen
- [x] Their look redone in the faces' letters (`dial.c`): a bezel that turns to set the minutes, wheels behind a tap on the time, icon keys, switches, a new ringing screen
- [x] Device: the bezel follows the finger at 35 fps (was 19); an alarm rang and lit the sleeping watch without USB, 4 s after the minute (it looks every 5 s)
- [x] "Time is up" screen; up to 5 alarms with days or once, snooze 9 min; a forgotten alarm rings 3 times for 3 min, then stops
- [x] Light and sound sliders with - and +; silent mode
- [x] Settings: face and theme pickers with real pictures, screen timeout, messages, Bluetooth
- [x] Quick QR: codes read by Apple's Vision in all themes (`tools/qr_read.swift`); links over 119 letters gave an empty card, fixed
- [x] Device: every app looks as in the simulator (`tools/shot.py`), settings and the old alarm kept
- [x] Fixed: the first app icon drew all 30 of them, 6 s without an answer, and they took 3.7 MB; now one by one
- [ ] Device: wheels and sliders under a finger, flashlight brightness
- [ ] Device: scan a code from the glass with the iPhone

## Phase 5: Games - on the watch since 31 Dec
- [x] One frame for all games (`ui/game.c`): best score kept in flash for every mode, pause, restart, exit, the end screen. Top button = pause and go on, bottom = out
- [x] A moving game pauses by itself when the screen goes dark, an alarm rings or a call comes, and waits for the finger after a pause
- [x] The board games stay as you left them until you open them again (not over a restart)
- [x] 2048: tiles glide, the move comes before the finger leaves; 2+2+4 no longer turns into 8 in one move
- [x] Mines: long press or the Flag key marks, a number with all its flags opens the rest, best time
- [x] Blocks: drag with a preview, 31 shapes, "No more room" ends the game
- [x] Snake: swipes, two turns in one stroke, 4 modes. Simon: four notes, press at once, it gets faster. Orbit (Flappy Orb): jumps on the press
- [x] Ping-pong: starts on touch, 3 levels, up to 5. Tic-tac-toe: the watch counts a full board as a draw now; a mode with 3 marks. Four in a row: against the watch or a friend
- [x] Duel: the players take turns, three rounds each, or alone
- [x] Yes or no: new ring. Magic 8 ball: short answers are large
- [x] The rules and the watch's moves are apart from the screens (`ui/rules.c`) and tested
- [x] Device: Orbit 43, Ping-pong 48 frames a second, Four in a row answers in 0.1 s, bests are there after a restart
- [x] Played by touch in the simulator: a swipe may start on the pause or mode key, a finger may roll over a cell's border (Mines, Tic-tac-toe), the edge columns of Four in a row reach past the board, a piece in Blocks finds the nearest place it fits, the end card ignores the first 0.4 s, 2048 and Blocks say what to do
- [x] Game sounds 40% quieter, the calculator is silent
- [ ] Device: swipes under a finger

## Phase 6: Bluetooth
- [x] The links stay while the screen is dark, the radio listens every 1.8 s; an iPhone that went away finds the watch by slow advertising. Seen with the Mac
- [x] A computer that was quicker no longer keeps the iPhone from its place; the Mac is known in 0.1 s (was 8 s)
- [x] Messages in the dark go into the list without a sound, a call lights the screen
- [x] Device: the iPhone stays connected through screen off and on, and through 5 minutes of real sleep without USB
- [ ] Open: after a restart of the watch the iPhone came back within 4 s, hung up before encryption (reason 19) and gave up. Likely it still held the old link (6 s). The watch now stays quiet for 8 s after a start and lets a known phone encrypt first. Not proven with the iPhone yet
- [ ] Device: a night with the iPhone connected: battery and clock
- [ ] Debug service: only for paired devices
- [x] Remote: a touchpad mode (slide, tap, hold for the right button or a drag, the right side scrolls) next to the air mouse; both speed up with the hand, the air one is smoothed. The watch slowed the Mac's own 15 ms link to 50 ms, now it leaves it; the gyroscope is read twice as often
- [ ] Device: how the pointer feels under a real finger and hand
- [ ] Camera and music with iPhone
- [x] Find iPhone: only the iPhone plays, a step louder each time; Stop, leaving the app, a pause on the iPhone or 30 s end it and bring the volume back. Before, it toggled play and volume on the Mac too and had no Stop
- [ ] Device: Find iPhone with the real iPhone
- [ ] Find the watch from the iPhone (idea: a reminder called "Find watch" makes it ring)
- [ ] Device: iPhone 16 and MacBook Air M4

## Phase 7: Faces and themes - on the watch since 31 Dec
- [x] Faces: Ultra (new, in place of Cyberpunk: seconds round the rim, battery, steps, next alarm), Matrix (real falling glyphs, dark behind the time), Analog (new: sunray dial, batons, steps, date, battery on the rim where no hand reaches it), Minimal and Sport with large digits (`font_face_*`)
- [x] Page dots only for a moment after a swipe
- [x] Themes: 6 in place of 8. Instrument is now Ultra, Nothing is now Silence, Slate is now Titanium; saved numbers still work. Matrix is soft green on black
- [x] Fixed: the screen could stay on the old face after a swipe (`slide.c`); a clock set within the same second showed late
- [x] Five more faces (`ui/faces.c`): California (cream dial in Titanium and Diagnostics, black in the others), Rings, Typograph, Modular (weather is empty until phase 8), Solar (`ui/sun.c`, no network)
- [x] Own numerals for California and Typograph, drawn by `tools/numerals.py`
- [x] Minutes of walking today (a minute with 60 steps or more, goal 30), kept in flash as `active`
- [x] Fixed: a clock set to the same hour and minute of another day kept the old date; new weather waited for the next minute
- [x] Device: painting a face takes 0.25-0.6 s once, 6.1 MB PSRAM free (was 2.4), swipes 36-38 frames a second, California 15 steps a second
- [x] Fixed: Solar, Rings and Typograph came up without their picture when memory ran out; now it is freed and painted again
- [ ] Device: minutes of walking on a real walk
- [ ] `docs/index.html` and `docs/debug.html`: the new names, together with the next release
- [ ] Device: how smooth Ultra, Matrix and Analog are, how readable they are in daylight
- [ ] Decide on the honeycomb and carousel menus (they exist in `shell.c`, no theme uses them)

## Phase 8: Weather
- [x] Wi-Fi setup from the phone (`net.c`): QR code, temporary WPA2 network with a new password each time, page for the network and its password. On the watch it opens and closes, 18 KB of internal memory stay free
- [x] UI variables moved to PSRAM (`linker.lf`): Wi-Fi did not fit before; 75 KB of internal memory free instead of 50, same drawing speed
- [x] Kyiv weather from Open-Meteo, with its age on screen, icons for day and night; Wi-Fi on only while loading; none shown after 6 hours; the time from NTP
- [ ] Device: join a real network from the iPhone, load the weather, the time over NTP, Bluetooth stays up

## Phase 9: Final pass
- [ ] Battery tuning from device logs: CPU speed, sensor and touch polling, sleep
- [ ] Full regression, web simulator, new web flasher build, README screenshots

## Later: only after the owner confirms
- [ ] Type a generated password into a computer over Bluetooth
- [ ] Offline 2FA codes
- [ ] iPhone notifications that wake the screen
- [ ] Quick settings panel: brightness, sound, flashlight, Bluetooth
- [ ] Touchpad and presentation mode for the remote
- [ ] Charging screen with a clock

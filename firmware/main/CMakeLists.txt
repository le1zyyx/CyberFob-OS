file(GLOB THEME_FONTS ${CMAKE_CURRENT_LIST_DIR}/../../ui/fonts/font_*_*.c)
idf_component_register(SRCS main.c timekeep.c trace.c ble.c net.c debug.c ../../ui/imu.c ../../ui/doodle.c ../../ui/shell.c ../../ui/apps.c
                            ../../ui/tools.c ../../ui/weather.c ../../ui/game.c ../../ui/games.c ../../ui/boards.c ../../ui/rules.c ../../ui/watch.c ../../ui/faces.c ../../ui/paint.c ../../ui/sun.c ../../ui/sound.c ../../ui/step.c
                            ../../ui/rng.c ../../ui/power.c ../../ui/profile.c ../../ui/theme.c ../../ui/phone.c
                            ../../ui/mic.c ../../ui/battery.c ../../ui/charge.c ../../ui/clock.c ../../ui/slide.c ../../ui/controls.c ../../ui/dial.c
                            ../../ui/timers.c ../../ui/alarms.c ../../ui/settings.c ${THEME_FONTS}
                       INCLUDE_DIRS ../../ui
                       LDFRAGMENTS linker.lf)

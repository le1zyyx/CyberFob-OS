cmake_minimum_required(VERSION 3.16)
project(fobsim C CXX)

set(LV_BUILD_CONF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h CACHE PATH "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
add_subdirectory(../third_party/lvgl lvgl)

file(GLOB THEME_FONTS ../ui/fonts/font_*_*.c)
set(UI ../ui/imu.c ../ui/doodle.c ../ui/shell.c ../ui/apps.c ../ui/tools.c ../ui/weather.c ../ui/game.c ../ui/games.c ../ui/boards.c ../ui/rules.c ../ui/watch.c ../ui/faces.c ../ui/paint.c ../ui/sun.c
       ../ui/sound.c ../ui/step.c ../ui/rng.c ../ui/power.c ../ui/profile.c ../ui/theme.c ../ui/phone.c
       ../ui/mic.c ../ui/battery.c ../ui/charge.c ../ui/clock.c ../ui/slide.c ../ui/controls.c ../ui/dial.c ../ui/timers.c
       ../ui/alarms.c ../ui/settings.c ${THEME_FONTS})

if(EMSCRIPTEN)
    # emcmake cmake -S sim -B build-web && cmake --build build-web  ->  sim/web/cyberfob.js + cyberfob.wasm
    set(APP cyberfob)
    add_executable(cyberfob wasm.c fakephone.c ${UI})
    set_target_properties(cyberfob PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/web)
    target_link_options(cyberfob PRIVATE -sMODULARIZE -sEXPORT_ES6 -sENVIRONMENT=web -sALLOW_MEMORY_GROWTH
                        -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU16,UTF8ToString)
else()
    set(APP fobsim)
    add_executable(fobsim main.c fakephone.c ${UI})
    target_compile_options(fobsim PRIVATE -fsanitize=bounds -fsanitize-trap=bounds) # a write past an array stops the run
    add_executable(logic_test logic_test.c ../ui/rng.c ../ui/step.c ../ui/battery.c ../ui/imu.c ../ui/clock.c ../ui/sun.c ../ui/alarms.c ../ui/rules.c)
    target_include_directories(logic_test PRIVATE ../ui)
    target_link_libraries(logic_test PRIVATE m)
endif()
target_include_directories(${APP} PRIVATE ../ui)
target_compile_options(${APP} PRIVATE -O2 -Wall -Wextra)
target_link_libraries(${APP} PRIVATE lvgl m)

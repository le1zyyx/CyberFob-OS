cmake_minimum_required(VERSION 3.16)
project(fobsim C CXX)

set(LV_BUILD_CONF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h CACHE PATH "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
add_subdirectory(../third_party/lvgl lvgl)

file(GLOB THEME_FONTS ../ui/fonts/font_*_*.c)
set(UI ../ui/imu.c ../ui/doodle.c ../ui/shell.c ../ui/apps.c ../ui/tools.c ../ui/games.c ../ui/watch.c
       ../ui/sound.c ../ui/step.c ../ui/rng.c ../ui/power.c ../ui/profile.c ../ui/theme.c ../ui/phone.c
       ../ui/mic.c ${THEME_FONTS})

# the owner's own extras, kept out of the public repo (private/ is gitignored): the AITU mark on the badge
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../private/aitu_mark.c)
    list(APPEND UI ../private/aitu_mark.c)
    add_compile_definitions(CYBERFOB_AITU)
endif()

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
    add_executable(logic_test logic_test.c ../ui/rng.c ../ui/step.c)
    target_include_directories(logic_test PRIVATE ../ui)
endif()
target_include_directories(${APP} PRIVATE ../ui)
target_compile_options(${APP} PRIVATE -O2 -Wall -Wextra)
target_link_libraries(${APP} PRIVATE lvgl m)

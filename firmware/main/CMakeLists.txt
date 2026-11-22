file(GLOB THEME_FONTS ${CMAKE_CURRENT_LIST_DIR}/../../ui/fonts/font_*_*.c)
idf_component_register(SRCS main.c ble.c debug.c ../../ui/imu.c ../../ui/doodle.c ../../ui/shell.c ../../ui/apps.c
                            ../../ui/tools.c ../../ui/games.c ../../ui/watch.c ../../ui/sound.c ../../ui/step.c
                            ../../ui/rng.c ../../ui/power.c ../../ui/profile.c ../../ui/theme.c ../../ui/phone.c
                            ../../ui/mic.c ${THEME_FONTS}
                       INCLUDE_DIRS ../../ui)

# the owner's own extras, kept out of the public repo (private/ is gitignored): the AITU mark on the badge
if(EXISTS ${CMAKE_CURRENT_LIST_DIR}/../../private/aitu_mark.c AND NOT DEFINED ENV{CYBERFOB_PUBLIC}) # the release is built without it
    target_sources(${COMPONENT_LIB} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../../private/aitu_mark.c)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CYBERFOB_AITU)
endif()

/* The home screen: five watchfaces, swiped horizontally; a tap opens the launcher. */
#pragma once
#include "lvgl.h"

void watch_create(lv_obj_t *scr);
void watch_update(void);
void watch_refresh(void); /* the same, even if the minute is the same */              /* time, battery or steps changed */
void watch_rebuild(void);             /* the theme changed: new faces in the new inks */
int watch_face(void);
void watch_set_face(int i, bool anim);
int watch_faces(void);
const char *watch_face_name(int i);
void watch_picture(int face, int theme, lv_draw_buf_t *out); /* that face in that theme, half its size, RGB565, on this theme's background */

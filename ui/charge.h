/* The battery screens on top of everything: charging, low, and empty just before the host switches off. */
#pragma once
#include <stdbool.h>

void charge_update(int percent, int state); /* BAT_* from battery.h; call on every change */
void charge_empty(bool on);                 /* the last screen; stays until the power goes or USB comes */
bool charge_dismiss(void);                  /* a button closes it; false if there was nothing to close */
const char *charge_where(void);             /* "charging", "low", "empty" or NULL */

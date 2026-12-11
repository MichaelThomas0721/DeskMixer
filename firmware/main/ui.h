#pragma once
#include <stdbool.h>
#include "cJSON.h"

/* Builds the mixer screen. Call with the display lock held. */
void ui_init(void);
/* Shows a {"t":"state"} message from the PC. Call with the display lock held. */
void ui_apply_state(const cJSON *state);

/* From main.c: queue one JSON line for the PC, and whether the PC spoke in the last 5 s. */
void link_send(const char *json);
bool link_connected(void);

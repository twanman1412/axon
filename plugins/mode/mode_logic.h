#ifndef AXON_MODE_LOGIC_H
#define AXON_MODE_LOGIC_H

#include <stdbool.h>
#include <stddef.h>

#include "mode.h"

/* "mode." + name + ".key" + NUL */
#define MODE_KEY_EVENT_MAX (5 + AXON_MODE_NAME_MAX + 4 + 1)

/* 1..AXON_MODE_NAME_MAX bytes of [a-z0-9_-]. */
bool mode_name_valid(const char *name);

/* Writes "mode.<name>.key" into buf (MODE_KEY_EVENT_MAX bytes) for a valid name.
 * Returns false, leaving buf untouched, for an invalid one. */
bool mode_key_event(char buf[MODE_KEY_EVENT_MAX], const char *name);

/* Copies name without leading/trailing spaces and tabs into out
 * (AXON_MODE_NAME_MAX + 1 bytes). False when the result would not fit. */
bool mode_trim(char out[AXON_MODE_NAME_MAX + 1], const char *name);

#endif

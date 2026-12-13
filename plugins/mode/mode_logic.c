#include "mode_logic.h"

#include <stdio.h>
#include <string.h>

bool mode_name_valid(const char *name) {
    if (!name)
        return false;
    size_t n = 0;
    for (; name[n]; n++) {
        char c = name[n];
        if (n >= AXON_MODE_NAME_MAX ||
            !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return false;
    }
    return n > 0;
}

bool mode_key_event(char buf[MODE_KEY_EVENT_MAX], const char *name) {
    if (!mode_name_valid(name))
        return false;
    snprintf(buf, MODE_KEY_EVENT_MAX, "mode.%s.key", name);
    return true;
}

bool mode_trim(char out[AXON_MODE_NAME_MAX + 1], const char *name) {
    if (!name)
        return false;
    while (*name == ' ' || *name == '\t')
        name++;
    size_t n = strlen(name);
    while (n > 0 && (name[n - 1] == ' ' || name[n - 1] == '\t'))
        n--;
    if (n > AXON_MODE_NAME_MAX)
        return false;
    memcpy(out, name, n);
    out[n] = '\0';
    return true;
}

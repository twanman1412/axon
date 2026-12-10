#ifndef AXON_CONFIG_H
#define AXON_CONFIG_H

struct config;

/* Parse INI-style text: [section], key = value, ';' / '#' comments. Malformed lines
 * become diagnostics. Never returns NULL except on allocation failure. */
struct config *config_parse(const char *text);
/* Missing or unreadable file yields an empty config. */
struct config *config_load(const char *path);
/* NULL when absent. Later duplicates override earlier ones. */
const char *config_get(const struct config *c, const char *section, const char *key);
void config_free(struct config *c);

#endif

#ifndef AXON_REGISTRY_H
#define AXON_REGISTRY_H

#include <axon/axon.h>
#include <stdint.h>

struct config;

/* Identity of a registering plugin. The registry keeps the pointer; the caller
 * keeps the owner alive for the registry's lifetime. */
struct owner {
    const char *name;
    int32_t priority;
    const struct axon_host *host;
};

struct registry;

/* cfg may be NULL; it is only borrowed ([conflicts] command.<name> = <plugin>). */
struct registry *registry_new(const struct config *cfg);
void registry_free(struct registry *r);

/* AXON_OK, AXON_ERR_CONFLICT when a base already exists, AXON_ERR on bad args/OOM. */
int reg_provide(struct registry *r, const struct owner *o, const char *name, uint32_t major,
                uint32_t minor, const void *vt, void *self);
/* The replacer becomes the base (wrappers stay on top). A second replace conflicts. */
int reg_replace(struct registry *r, const struct owner *o, const char *name, uint32_t major,
                uint32_t minor, const void *vt, void *self);
/* Returns the wrapper's `next` ref; NULL when there is no base. */
const struct axon_service_ref *reg_wrap(struct registry *r, const struct owner *o, const char *name,
                                        uint32_t major, const void *vt, void *self);
/* The chain head (stable pointer); NULL when absent or base minor < min_minor. */
const struct axon_service_ref *reg_get(struct registry *r, const char *name, uint32_t major,
                                       uint32_t min_minor);

/* Owner of the chain head (the outermost layer); NULL when there is no base. */
const struct owner *reg_head_owner(struct registry *r, const char *name, uint32_t major);

int reg_command_add(struct registry *r, const struct owner *o, const char *name, axon_command_fn fn,
                    void *ud);
/* Returns the command's return value; AXON_ERR_NOT_FOUND when unknown. */
int reg_command_run(struct registry *r, const char *name, const char *args);

int reg_subscribe(struct registry *r, const struct owner *o, const char *event, axon_event_fn fn,
                  void *ud);
/* AXON_CONSUMED if a handler consumed the event, else AXON_CONTINUE. */
int reg_emit(struct registry *r, const char *event, const void *payload);

/* Undo everything o registered (a plugin skipped after init): its service layers
 * (a replaced base comes back), commands and subscriptions. */
void reg_remove_owner(struct registry *r, const struct owner *o);

#endif

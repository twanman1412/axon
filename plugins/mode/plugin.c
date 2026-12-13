#include <string.h>

#include "axon/axon.h"
#include "mode.h"
#include "mode_logic.h"

#define DEFAULT_MODE "normal"

static struct {
    const struct axon_host *host; /* the service vtable has no host parameter */
    char current[AXON_MODE_NAME_MAX + 1];
    char key_event[MODE_KEY_EVENT_MAX];
} M;

static const char *svc_current(void *self) {
    (void)self;
    return M.current;
}

static int svc_set(void *self, const char *name) {
    (void)self;
    char ev[MODE_KEY_EVENT_MAX];
    if (!mode_key_event(ev, name))
        return AXON_ERR;
    if (strcmp(name, M.current) == 0)
        return AXON_OK;
    strcpy(M.current, name);
    strcpy(M.key_event, ev);
    M.host->emit(M.host, AXON_MODE_EVENT_CHANGED, M.current);
    return AXON_OK;
}

static const struct axon_mode_v1 mode_vt = {
    .size = sizeof(struct axon_mode_v1),
    .current = svc_current,
    .set = svc_set,
};

/* Hand the key to the current mode's handlers. Copy the event name first: a
 * handler that switches modes rewrites M.key_event mid-emit. */
static int on_key(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)ud;
    char ev[MODE_KEY_EVENT_MAX];
    strcpy(ev, M.key_event);
    return h->emit(h, ev, payload);
}

static int cmd_set(const struct axon_host *h, const char *args, void *ud) {
    (void)ud;
    char name[AXON_MODE_NAME_MAX + 1];
    if (!mode_trim(name, args) || svc_set(NULL, name) != AXON_OK) {
        h->log(h, AXON_LOG_WARN, "mode.set: invalid mode name '%s'", args ? args : "");
        return AXON_ERR;
    }
    return AXON_OK;
}

static int mode_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    M.host = h;
    const char *initial = h->config_get(h, "initial");
    if (initial && !mode_name_valid(initial)) {
        h->log(h, AXON_LOG_WARN, "invalid initial mode '%s', using '" DEFAULT_MODE "'", initial);
        initial = NULL;
    }
    if (!initial)
        initial = DEFAULT_MODE;
    strcpy(M.current, initial);
    mode_key_event(M.key_event, initial);

    int r = h->provide(h, AXON_MODE_SERVICE, AXON_MODE_MAJOR, AXON_MODE_MINOR, &mode_vt, NULL);
    if (r != AXON_OK)
        return r;
    if (h->register_command(h, "mode.set", cmd_set, NULL) != AXON_OK ||
        h->subscribe(h, AXON_EVENT_KEY, on_key, NULL) != AXON_OK)
        return AXON_ERR;
    return AXON_OK;
}

static const struct axon_service_decl provides[] = {
    {AXON_MODE_SERVICE, AXON_MODE_MAJOR, AXON_MODE_MINOR}, {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "mode",
    .version = "0.1",
    .priority = 0,
    .provides = provides,
    .init = mode_init,
};

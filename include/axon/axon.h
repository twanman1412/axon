#ifndef AXON_AXON_H
#define AXON_AXON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AXON_ABI_MAJOR 0
#define AXON_ABI_MINOR 1
#define AXON_EXPORT __attribute__((visibility("default")))
#if defined(__GNUC__) || defined(__clang__)
#define AXON_PRINTF(fmt, args) __attribute__((format(printf, fmt, args)))
#else
#define AXON_PRINTF(fmt, args)
#endif
/* In C++ a const object has internal linkage, so the C++ form gives the
 * descriptor C linkage (an extern definition) explicitly. */
#ifdef __cplusplus
#define AXON_PLUGIN extern "C" AXON_EXPORT const struct axon_plugin_desc axon_plugin
#else
#define AXON_PLUGIN AXON_EXPORT const struct axon_plugin_desc axon_plugin
#endif

typedef struct axon_pos {
    size_t line;
    size_t col;
} axon_pos; /* 0-based, col = byte offset */

enum axon_result {
    AXON_OK = 0,
    AXON_ERR = -1,
    AXON_ERR_CONFLICT = -2,
    AXON_ERR_UNDECLARED = -3,
    AXON_ERR_NOT_FOUND = -4
};
enum axon_event_result { AXON_CONTINUE = 0, AXON_CONSUMED = 1 };
enum axon_log_level { AXON_LOG_DEBUG, AXON_LOG_INFO, AXON_LOG_WARN, AXON_LOG_ERROR };

/* A service a plugin depends on or provides. Arrays end with {0}. */
struct axon_service_decl {
    const char *name;
    uint32_t major;
    uint32_t minor;
};
struct axon_service_ref {
    const void *vtable;
    void *self;
};

struct axon_host;
/* Exported by every plugin as `axon_plugin` (see AXON_PLUGIN). `size` must be
 * sizeof(struct axon_plugin_desc) as built: the struct may grow append-only,
 * and the loader skips a descriptor smaller than the smallest it knows. */
struct axon_plugin_desc {
    uint32_t size;
    uint32_t abi_major, abi_minor;
    const char *name, *version;
    int32_t priority;
    const struct axon_service_decl *deps; /* minor = minimum minor */
    const struct axon_service_decl *provides, *replaces, *wraps;
    int (*init)(const struct axon_host *host, void **ctx);
    void (*deinit)(void *ctx);
};

/* keys */
enum axon_key_code {
    AXON_KEY_CHAR = 1,
    AXON_KEY_ENTER,
    AXON_KEY_TAB,
    AXON_KEY_BACKSPACE,
    AXON_KEY_ESC,
    AXON_KEY_UP,
    AXON_KEY_DOWN,
    AXON_KEY_LEFT,
    AXON_KEY_RIGHT,
    AXON_KEY_HOME,
    AXON_KEY_END,
    AXON_KEY_PAGE_UP,
    AXON_KEY_PAGE_DOWN,
    AXON_KEY_DELETE
};
enum { AXON_MOD_SHIFT = 1, AXON_MOD_ALT = 2, AXON_MOD_CTRL = 4 };
struct axon_key_event {
    uint32_t code;
    uint32_t codepoint;
    uint32_t mods;
};
struct axon_resize_event {
    uint32_t rows, cols;
};
struct axon_diagnostics_event {
    size_t count;
    const char *const *messages;
};
#define AXON_EVENT_STARTUP "startup"         /* payload NULL */
#define AXON_EVENT_SHUTDOWN "shutdown"       /* payload NULL */
#define AXON_EVENT_KEY "key"                 /* const struct axon_key_event * */
#define AXON_EVENT_RESIZE "resize"           /* const struct axon_resize_event * */
#define AXON_EVENT_DIAGNOSTICS "diagnostics" /* const struct axon_diagnostics_event * */

/* drawing */
#define AXON_COLOR_DEFAULT 0xFFFFFFFFu /* else 0x00RRGGBB */
enum { AXON_ATTR_BOLD = 1, AXON_ATTR_ITALIC = 2, AXON_ATTR_UNDERLINE = 4, AXON_ATTR_REVERSE = 8 };
struct axon_style {
    uint32_t fg, bg;
    uint16_t attrs;
};
typedef int32_t axon_region; /* < 0 = invalid */
#define AXON_REGION_MAIN 0
enum axon_region_kind { AXON_REGION_EDGE, AXON_REGION_ROW };
enum axon_edge { AXON_EDGE_TOP, AXON_EDGE_BOTTOM, AXON_EDGE_LEFT, AXON_EDGE_RIGHT };
/* `size` must be sizeof(struct axon_region_spec) as built (append-only growth);
 * claim_region rejects a smaller spec. Initialise with designated initialisers. */
struct axon_region_spec {
    uint32_t size;
    uint32_t kind;      /* enum axon_region_kind */
    uint32_t edge;      /* AXON_REGION_EDGE: enum axon_edge */
    uint32_t thickness; /* AXON_REGION_EDGE: rows (top/bottom) or cols (left/right) */
    int32_t row;        /* AXON_REGION_ROW: row < 0 counts from bottom */
};

typedef int (*axon_command_fn)(const struct axon_host *h, const char *args, void *ud);
typedef int (*axon_event_fn)(const struct axon_host *h, const char *event, const void *payload, void *ud);
typedef void (*axon_draw_fn)(const struct axon_host *h, axon_region region, void *ud);
typedef void (*axon_fd_fn)(const struct axon_host *h, int fd, uint32_t revents, void *ud);
typedef void (*axon_cb_fn)(const struct axon_host *h, void *ud);

struct axon_host {
    uint32_t size, abi_major, abi_minor;
    void *plugin; /* kernel-owned, opaque */
    int (*provide)(const struct axon_host *, const char *name, uint32_t major, uint32_t minor, const void *vtable, void *self);
    int (*replace)(const struct axon_host *, const char *name, uint32_t major, uint32_t minor, const void *vtable, void *self);
    /* Service vtables and minors. A vtable's first field `size` is the authority
     * on which members it has; the registered minor alone is not (a wrapper
     * built against an older minor may sit in front of a newer provider). A
     * consumer calling a member appended in a later minor must first check
     * vtable->size >= offsetof(member) + sizeof(member). A wrapper must forward
     * (to the inner ref `wrap` returns) or fill every member of the struct
     * version it was built against, and set `size` to that version's sizeof. */
    const struct axon_service_ref *(*wrap)(const struct axon_host *, const char *name, uint32_t major, const void *vtable, void *self);
    const struct axon_service_ref *(*get)(const struct axon_host *, const char *name, uint32_t major, uint32_t min_minor);
    int (*register_command)(const struct axon_host *, const char *name, axon_command_fn fn, void *ud);
    int (*run_command)(const struct axon_host *, const char *name, const char *args);
    int (*subscribe)(const struct axon_host *, const char *event, axon_event_fn fn, void *ud);
    int (*emit)(const struct axon_host *, const char *event, const void *payload); /* returns AXON_CONSUMED / AXON_CONTINUE */
    axon_region (*claim_region)(const struct axon_host *, const struct axon_region_spec *spec, axon_draw_fn fn, void *ud);
    void (*region_size)(const struct axon_host *, axon_region r, uint32_t *rows, uint32_t *cols);
    void (*draw_text)(const struct axon_host *, axon_region r, uint32_t row, uint32_t col, const char *utf8, size_t len, struct axon_style style);
    void (*fill)(const struct axon_host *, axon_region r, uint32_t row, uint32_t col, uint32_t rows, uint32_t cols, uint32_t codepoint, struct axon_style style);
    void (*set_cursor)(const struct axon_host *, axon_region r, uint32_t row, uint32_t col);
    void (*request_redraw)(const struct axon_host *);
    /* events: POLLIN/POLLOUT bits. Re-watching an fd you watch updates it; an fd
     * another plugin watches gives AXON_ERR_CONFLICT. */
    int (*watch_fd)(const struct axon_host *, int fd, uint32_t events, axon_fd_fn fn, void *ud);
    void (*unwatch_fd)(const struct axon_host *, int fd);
    int64_t (*add_timer)(const struct axon_host *, uint32_t ms, bool repeat, axon_cb_fn fn, void *ud);
    void (*cancel_timer)(const struct axon_host *, int64_t id);
    int (*post)(const struct axon_host *, axon_cb_fn fn, void *ud); /* the only thread-safe function */
    void (*log)(const struct axon_host *, int level, const char *fmt, ...) AXON_PRINTF(3, 4);
    const char *(*config_get)(const struct axon_host *, const char *key); /* scoped to [plugin.<name>] */
};

#ifdef __cplusplus
}
#endif

#endif

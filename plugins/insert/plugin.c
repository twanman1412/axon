#include <stddef.h>
#include <string.h>

#include "axon/axon.h"
#include "axon/buffer.h"
#include "cursor/cursor.h"
#include "mode/mode.h"

/* Insert mode: typing edits the buffer at the cursor through buffer.replace;
 * the cursor follows the edit by itself (it tracks buffer.changed). Esc returns
 * to normal. Keys with Ctrl or Alt, and unhandled special keys, fall through. */
static struct {
    const struct axon_service_ref *buffer, *cursor, *mode;
    bool active; /* in insert mode */
} I;

#define BUF ((const struct axon_buffer_v1 *)I.buffer->vtable)
#define CUR ((const struct axon_cursor_v1 *)I.cursor->vtable)
#define MODE ((const struct axon_mode_v1 *)I.mode->vtable)
#define INSERT "insert"

static int is_cont(char c) { return ((unsigned char)c & 0xC0) == 0x80; }

/* UTF-8 bytes of cp into out[4]; 0 for a surrogate or out-of-range value. */
static size_t utf8_encode(uint32_t cp, char *out) {
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp >= 0xD800 && cp <= 0xDFFF)
        return 0;
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    if (cp <= 0x10FFFF) {
        out[0] = (char)(0xF0 | (cp >> 18));
        out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[3] = (char)(0x80 | (cp & 0x3F));
        return 4;
    }
    return 0;
}

/* Line length without a trailing '\r'. */
static size_t eff_len(struct axon_line l) {
    return l.len > 0 && l.utf8[l.len - 1] == '\r' ? l.len - 1 : l.len;
}

static void insert_text(axon_pos p, const char *s, size_t n) {
    BUF->replace(I.buffer->self, BUF->current(I.buffer->self), p, p, s, n);
}

static void delete_range(axon_pos a, axon_pos b) {
    BUF->replace(I.buffer->self, BUF->current(I.buffer->self), a, b, "", 0);
}

static void backspace(axon_pos p) {
    axon_buffer_id id = BUF->current(I.buffer->self);
    if (p.col > 0) {
        struct axon_line l = BUF->line(I.buffer->self, id, p.line);
        size_t c = p.col - 1;
        while (c > 0 && is_cont(l.utf8[c]))
            c--;
        delete_range((axon_pos){p.line, c}, p);
    } else if (p.line > 0) { /* join with the line above, dropping its line end */
        struct axon_line prev = BUF->line(I.buffer->self, id, p.line - 1);
        delete_range((axon_pos){p.line - 1, eff_len(prev)}, p);
    }
}

static void delete_forward(axon_pos p) {
    axon_buffer_id id = BUF->current(I.buffer->self);
    struct axon_line l = BUF->line(I.buffer->self, id, p.line);
    if (p.col < eff_len(l)) {
        size_t c = p.col + 1;
        while (c < l.len && is_cont(l.utf8[c]))
            c++;
        delete_range(p, (axon_pos){p.line, c});
    } else if (p.line + 1 < BUF->line_count(I.buffer->self, id)) {
        delete_range(p, (axon_pos){p.line + 1, 0});
    }
}

static int on_key(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)ud;
    const struct axon_key_event *k = payload;
    if (k->mods & (AXON_MOD_CTRL | AXON_MOD_ALT))
        return AXON_CONTINUE;
    axon_pos p = CUR->get(I.cursor->self);
    switch (k->code) {
    case AXON_KEY_ESC:
        h->run_command(h, "mode.set", "normal");
        return AXON_CONSUMED;
    case AXON_KEY_CHAR: {
        char buf[4];
        size_t n = utf8_encode(k->codepoint, buf);
        if (n)
            insert_text(p, buf, n);
        return AXON_CONSUMED;
    }
    case AXON_KEY_TAB:
        insert_text(p, "\t", 1);
        return AXON_CONSUMED;
    case AXON_KEY_ENTER: {
        /* keep the line's own line ending in a CRLF file */
        struct axon_line l = BUF->line(I.buffer->self, BUF->current(I.buffer->self), p.line);
        if (l.len > 0 && l.utf8[l.len - 1] == '\r')
            insert_text(p, "\r\n", 2);
        else
            insert_text(p, "\n", 1);
        return AXON_CONSUMED;
    }
    case AXON_KEY_BACKSPACE:
        backspace(p);
        return AXON_CONSUMED;
    case AXON_KEY_DELETE:
        delete_forward(p);
        return AXON_CONSUMED;
    default:
        return AXON_CONTINUE;
    }
}

/* Entering insert lets the cursor sit at a line end; leaving steps back one
 * character (onto the last one typed) and clamps it again. */
static void sync_mode(const char *name) {
    bool now = name && strcmp(name, INSERT) == 0;
    if (now == I.active)
        return;
    I.active = now;
    if (now) {
        CUR->set_past_end(I.cursor->self, true);
    } else {
        CUR->move(I.cursor->self, 0, -1);
        CUR->set_past_end(I.cursor->self, false);
    }
}

static int on_mode(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)h;
    (void)event;
    (void)ud;
    sync_mode(payload);
    return AXON_CONTINUE;
}

static int insert_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    I.active = false;
    I.buffer = h->get(h, AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR);
    I.cursor = h->get(h, AXON_CURSOR_SERVICE, AXON_CURSOR_MAJOR, AXON_CURSOR_MINOR);
    I.mode = h->get(h, AXON_MODE_SERVICE, AXON_MODE_MAJOR, AXON_MODE_MINOR);
    if (!I.buffer || !I.cursor || !I.mode)
        return AXON_ERR;
    sync_mode(MODE->current(I.mode->self)); /* initial = insert in the config */
    if (h->subscribe(h, AXON_MODE_KEY_EVENT(INSERT), on_key, NULL) != AXON_OK ||
        h->subscribe(h, AXON_MODE_EVENT_CHANGED, on_mode, NULL) != AXON_OK)
        return AXON_ERR;
    return AXON_OK;
}

static const struct axon_service_decl deps[] = {
    {AXON_MODE_SERVICE, AXON_MODE_MAJOR, AXON_MODE_MINOR},
    {AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR},
    {AXON_CURSOR_SERVICE, AXON_CURSOR_MAJOR, AXON_CURSOR_MINOR},
    {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "insert",
    .version = "0.2",
    .priority = 0,
    .deps = deps,
    .init = insert_init,
};

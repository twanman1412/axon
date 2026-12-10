#include "keys.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define REPLACEMENT 0xFFFD

enum status { NEED_MORE, KEY, DROP };

struct result {
    enum status st;
    size_t used;
    struct axon_key_event ev;
};

static unsigned char *data_of(struct keydec *d)
{
    return d->heap ? d->heap : d->buf;
}

static struct result key(size_t used, uint32_t code, uint32_t cp, uint32_t mods)
{
    return (struct result){KEY, used, {code, cp, mods}};
}

static struct result decode_utf8(const unsigned char *p, size_t len)
{
    unsigned char b = p[0];
    size_t need;
    uint32_t cp;
    if (b >= 0xC2 && b <= 0xDF) {
        need = 2;
        cp = b & 0x1F;
    } else if (b >= 0xE0 && b <= 0xEF) {
        need = 3;
        cp = b & 0x0F;
    } else if (b >= 0xF0 && b <= 0xF4) {
        need = 4;
        cp = b & 0x07;
    } else {
        return key(1, AXON_KEY_CHAR, REPLACEMENT, 0);
    }
    for (size_t i = 1; i < need; i++) {
        if (i >= len)
            return (struct result){NEED_MORE, 0, {0, 0, 0}};
        unsigned char c = p[i];
        unsigned char lo = 0x80, hi = 0xBF;
        if (i == 1) {
            if (b == 0xE0)
                lo = 0xA0;
            else if (b == 0xED)
                hi = 0x9F;
            else if (b == 0xF0)
                lo = 0x90;
            else if (b == 0xF4)
                hi = 0x8F;
        }
        if (c < lo || c > hi)
            return key(i, AXON_KEY_CHAR, REPLACEMENT, 0);
        cp = (cp << 6) | (c & 0x3F);
    }
    return key(need, AXON_KEY_CHAR, cp, 0);
}

static uint32_t mods_from_param(unsigned v)
{
    return v >= 1 ? (uint32_t)(v - 1) & 7u : 0;
}

/* p points just after "ESC ["; len bytes available. */
static struct result decode_csi(const unsigned char *p, size_t len)
{
    size_t i = 0;
    while (i < len && p[i] >= 0x30 && p[i] <= 0x3F)
        i++;
    while (i < len && p[i] >= 0x20 && p[i] <= 0x2F)
        i++;
    if (i >= len)
        return (struct result){NEED_MORE, 0, {0, 0, 0}};
    unsigned char fin = p[i];
    size_t used = 2 + i + 1;
    if (fin < 0x40 || fin > 0x7E)
        return (struct result){DROP, 2 + i, {0, 0, 0}}; /* malformed: drop prefix */

    unsigned params[2] = {0, 0};
    size_t np = 0;
    for (size_t j = 0; j < i; j++) {
        if (p[j] >= '0' && p[j] <= '9') {
            if (np < 2 && params[np] < 100000)
                params[np] = params[np] * 10 + (unsigned)(p[j] - '0');
        } else if (p[j] == ';') {
            np++;
        } else {
            return (struct result){DROP, used, {0, 0, 0}};
        }
    }
    uint32_t mods = mods_from_param(params[1]);
    uint32_t code = 0;
    switch (fin) {
    case 'A': code = AXON_KEY_UP; break;
    case 'B': code = AXON_KEY_DOWN; break;
    case 'C': code = AXON_KEY_RIGHT; break;
    case 'D': code = AXON_KEY_LEFT; break;
    case 'H': code = AXON_KEY_HOME; break;
    case 'F': code = AXON_KEY_END; break;
    case '~':
        switch (params[0]) {
        case 1: case 7: code = AXON_KEY_HOME; break;
        case 4: case 8: code = AXON_KEY_END; break;
        case 5: code = AXON_KEY_PAGE_UP; break;
        case 6: code = AXON_KEY_PAGE_DOWN; break;
        case 3: code = AXON_KEY_DELETE; break;
        default: break;
        }
        break;
    default: break;
    }
    if (code == 0)
        return (struct result){DROP, used, {0, 0, 0}};
    return key(used, code, 0, mods);
}

static struct result decode_one(const unsigned char *p, size_t len)
{
    unsigned char b = p[0];
    if (b == 0x1B) {
        if (len < 2)
            return (struct result){NEED_MORE, 0, {0, 0, 0}};
        if (p[1] == '[')
            return decode_csi(p + 2, len - 2);
        if (p[1] == 'O') {
            if (len < 3)
                return (struct result){NEED_MORE, 0, {0, 0, 0}};
            uint32_t code = 0;
            switch (p[2]) {
            case 'A': code = AXON_KEY_UP; break;
            case 'B': code = AXON_KEY_DOWN; break;
            case 'C': code = AXON_KEY_RIGHT; break;
            case 'D': code = AXON_KEY_LEFT; break;
            case 'H': code = AXON_KEY_HOME; break;
            case 'F': code = AXON_KEY_END; break;
            default: break;
            }
            if (code)
                return key(3, code, 0, 0);
            return key(2, AXON_KEY_CHAR, 'O', AXON_MOD_ALT);
        }
        if (p[1] == 0x1B) /* ESC ESC: resolved at once, never recurse */
            return key(2, AXON_KEY_ESC, 0, AXON_MOD_ALT);
        struct result r = decode_one(p + 1, len - 1); /* p[1] != ESC */
        if (r.st == KEY)
            r.ev.mods |= AXON_MOD_ALT;
        if (r.st != NEED_MORE)
            r.used += 1;
        return r;
    }
    if (b >= 0x80)
        return decode_utf8(p, len);
    switch (b) {
    case 0: return key(1, AXON_KEY_CHAR, ' ', AXON_MOD_CTRL);
    case 8: case 127: return key(1, AXON_KEY_BACKSPACE, 0, 0);
    case 9: return key(1, AXON_KEY_TAB, 0, 0);
    case 10: case 13: return key(1, AXON_KEY_ENTER, 0, 0);
    default: break;
    }
    if (b <= 26)
        return key(1, AXON_KEY_CHAR, 'a' + b - 1, AXON_MOD_CTRL);
    if (b <= 31) /* FS GS RS US -> Ctrl+\ ] ^ _ */
        return key(1, AXON_KEY_CHAR, '@' + b, AXON_MOD_CTRL);
    return key(1, AXON_KEY_CHAR, b, 0);
}

/* Decode up to cap keys; with force, incomplete sequences are resolved. */
static size_t run(struct keydec *d, struct axon_key_event *out, size_t cap,
                  bool force)
{
    unsigned char *p = data_of(d);
    size_t off = 0, count = 0;
    while (off < d->len && count < cap) {
        struct result r = decode_one(p + off, d->len - off);
        if (r.st == NEED_MORE) {
            if (!force)
                break;
            if (p[off] == 0x1B) {
                if (d->len - off == 1 || p[off + 1] >= 0x80) {
                    r = key(1, AXON_KEY_ESC, 0, 0);
                } else {
                    r = key(2, AXON_KEY_CHAR, p[off + 1], AXON_MOD_ALT);
                }
            } else {
                r = key(d->len - off, AXON_KEY_CHAR, REPLACEMENT, 0);
            }
        }
        off += r.used;
        if (r.st == KEY)
            out[count++] = r.ev;
    }
    if (off > 0) {
        memmove(p, p + off, d->len - off);
        d->len -= off;
    }
    return count;
}

size_t keydec_feed(struct keydec *d, const unsigned char *bytes, size_t n,
                   struct axon_key_event *out, size_t cap)
{
    if (n > 0) {
        size_t need = d->len + n;
        if (need > sizeof d->buf && need > d->cap) {
            size_t ncap = d->cap ? d->cap : 64;
            while (ncap < need)
                ncap *= 2;
            unsigned char *nh = malloc(ncap);
            if (!nh)
                return run(d, out, cap, false); /* OOM: drop the new bytes */
            memcpy(nh, data_of(d), d->len);
            free(d->heap);
            d->heap = nh;
            d->cap = ncap;
        }
        memcpy(data_of(d) + d->len, bytes, n);
        d->len += n;
    }
    return run(d, out, cap, false);
}

bool keydec_pending(const struct keydec *d)
{
    return d->len > 0;
}

size_t keydec_flush(struct keydec *d, struct axon_key_event *out, size_t cap)
{
    return run(d, out, cap, true);
}

void keydec_free(struct keydec *d)
{
    free(d->heap);
    d->heap = NULL;
    d->cap = 0;
    d->len = 0;
}

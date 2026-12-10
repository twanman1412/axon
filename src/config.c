#include "config.h"
#include "diag.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct entry {
    char *section;
    char *key;
    char *value;
};

struct config {
    struct entry *e;
    size_t n, cap;
};

static char *dupn(const char *s, size_t n) {
    char *d = malloc(n + 1);
    if (d) {
        memcpy(d, s, n);
        d[n] = '\0';
    }
    return d;
}

static void set(struct config *c, const char *sec, const char *key, size_t klen,
                const char *val, size_t vlen) {
    for (size_t i = 0; i < c->n; i++) {
        struct entry *e = &c->e[i];
        if (strcmp(e->section, sec) == 0 && strlen(e->key) == klen &&
            memcmp(e->key, key, klen) == 0) {
            char *v = dupn(val, vlen);
            if (v) {
                free(e->value);
                e->value = v;
            }
            return;
        }
    }
    if (c->n == c->cap) {
        size_t nc = c->cap ? c->cap * 2 : 16;
        struct entry *ne = realloc(c->e, nc * sizeof *ne);
        if (!ne)
            return;
        c->e = ne;
        c->cap = nc;
    }
    struct entry e = {strdup(sec), dupn(key, klen), dupn(val, vlen)};
    if (!e.section || !e.key || !e.value) {
        free(e.section);
        free(e.key);
        free(e.value);
        return;
    }
    c->e[c->n++] = e;
}

/* Cut an inline comment: ';' or '#' preceded by whitespace. Returns new end. */
static const char *strip_comment(const char *s, const char *end) {
    for (const char *p = s + 1; p < end; p++)
        if ((*p == ';' || *p == '#') && isspace((unsigned char)p[-1]))
            return p;
    return end;
}

struct config *config_parse(const char *text) {
    struct config *c = calloc(1, sizeof *c);
    if (!c)
        return NULL;
    char *section = strdup("");
    if (!section)
        return c;
    size_t lineno = 0;
    const char *p = text ? text : "";
    while (*p) {
        const char *eol = strchr(p, '\n');
        const char *end = eol ? eol : p + strlen(p);
        const char *next = eol ? eol + 1 : end;
        lineno++;
        const char *s = p;
        while (s < end && isspace((unsigned char)*s))
            s++;
        if (s < end && *s != ';' && *s != '#') {
            end = strip_comment(s, end);
            while (end > s && isspace((unsigned char)end[-1]))
                end--;
            if (*s == '[' && end[-1] == ']') {
                char *ns = dupn(s + 1, (size_t)(end - s) - 2);
                if (ns) {
                    free(section);
                    section = ns;
                }
            } else {
                const char *eq = memchr(s, '=', (size_t)(end - s));
                const char *ke = eq;
                while (eq && ke > s && isspace((unsigned char)ke[-1]))
                    ke--;
                if (!eq || ke == s) {
                    diag_add("config line %zu: expected key = value", lineno);
                } else {
                    const char *vs = eq + 1;
                    while (vs < end && isspace((unsigned char)*vs))
                        vs++;
                    set(c, section, s, (size_t)(ke - s), vs, (size_t)(end - vs));
                }
            }
        }
        p = next;
    }
    free(section);
    return c;
}

struct config *config_load(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f)
        return config_parse("");
    size_t cap = 4096, len = 0;
    char *buf = malloc(cap);
    while (buf) {
        size_t r = fread(buf + len, 1, cap - len - 1, f);
        len += r;
        if (r == 0)
            break;
        if (len + 1 >= cap) {
            char *nb = realloc(buf, cap *= 2);
            if (!nb) {
                free(buf);
                buf = NULL;
            } else {
                buf = nb;
            }
        }
    }
    fclose(f);
    if (!buf)
        return config_parse("");
    buf[len] = '\0';
    struct config *c = config_parse(buf);
    free(buf);
    return c;
}

const char *config_get(const struct config *c, const char *section, const char *key) {
    if (!c)
        return NULL;
    for (size_t i = 0; i < c->n; i++)
        if (strcmp(c->e[i].section, section) == 0 && strcmp(c->e[i].key, key) == 0)
            return c->e[i].value;
    return NULL;
}

void config_free(struct config *c) {
    if (!c)
        return;
    for (size_t i = 0; i < c->n; i++) {
        free(c->e[i].section);
        free(c->e[i].key);
        free(c->e[i].value);
    }
    free(c->e);
    free(c);
}

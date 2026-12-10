#include "layout.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "diag.h"

struct seen {
    char *owner;
    int32_t row;
};

static struct seen *seen_list;
static size_t seen_n, seen_cap;

void layout_reset_diag(void)
{
    for (size_t i = 0; i < seen_n; i++)
        free(seen_list[i].owner);
    free(seen_list);
    seen_list = NULL;
    seen_n = seen_cap = 0;
}

/* Returns true when newly recorded. */
static bool seen_add(const char *owner, int32_t row)
{
    for (size_t i = 0; i < seen_n; i++)
        if (seen_list[i].row == row && strcmp(seen_list[i].owner, owner) == 0)
            return false;
    if (seen_n == seen_cap) {
        size_t cap = seen_cap ? seen_cap * 2 : 8;
        struct seen *p = realloc(seen_list, cap * sizeof *p);
        if (!p)
            return true;
        seen_list = p;
        seen_cap = cap;
    }
    char *dup = strdup(owner);
    if (!dup)
        return true;
    seen_list[seen_n++] = (struct seen){dup, row};
    return true;
}

static const struct rect ZERO = {0, 0, 0, 0};

static bool phys_row(const struct layout_claim *c, uint32_t rows, uint32_t *r)
{
    int64_t p = c->spec.row >= 0 ? (int64_t)c->spec.row : (int64_t)rows + c->spec.row;
    if (p < 0 || p >= (int64_t)rows)
        return false;
    *r = (uint32_t)p;
    return true;
}

static bool beats(const struct layout_claim *a, const struct layout_claim *b)
{
    if (a->priority != b->priority)
        return a->priority > b->priority;
    return a->seq < b->seq;
}

/* Winner of the contenders for physical row r. */
static size_t row_winner(uint32_t rows, const struct layout_claim *claims, size_t n,
                         const struct config *cfg, uint32_t r)
{
    size_t best = n;
    for (size_t i = 0; i < n; i++) {
        uint32_t p;
        if (claims[i].spec.kind != AXON_REGION_ROW || !phys_row(&claims[i], rows, &p) || p != r)
            continue;
        if (best == n || beats(&claims[i], &claims[best]))
            best = i;
    }
    if (!cfg)
        return best;
    for (size_t i = 0; i < n; i++) {
        uint32_t p;
        if (claims[i].spec.kind != AXON_REGION_ROW || !phys_row(&claims[i], rows, &p) || p != r)
            continue;
        char key[32];
        snprintf(key, sizeof key, "row.%d", (int)claims[i].spec.row);
        const char *want = config_get(cfg, "conflicts", key);
        if (!want)
            continue;
        size_t cw = n;
        for (size_t j = 0; j < n; j++) {
            uint32_t q;
            if (claims[j].spec.kind != AXON_REGION_ROW || !phys_row(&claims[j], rows, &q) ||
                q != r || strcmp(claims[j].owner, want) != 0)
                continue;
            if (cw == n || beats(&claims[j], &claims[cw]))
                cw = j;
        }
        if (cw != n)
            return cw;
    }
    return best;
}

static const struct layout_claim *sort_claims;

static int cmp_idx(const void *pa, const void *pb)
{
    const struct layout_claim *a = &sort_claims[*(const size_t *)pa];
    const struct layout_claim *b = &sort_claims[*(const size_t *)pb];
    if (a->priority != b->priority)
        return a->priority > b->priority ? -1 : 1;
    if (a->seq != b->seq)
        return a->seq < b->seq ? -1 : 1;
    return 0;
}

static void trim(struct rect *R, const bool *abs)
{
    while (R->rows > 0 && abs[R->row]) {
        R->row++;
        R->rows--;
    }
    while (R->rows > 0 && abs[R->row + R->rows - 1])
        R->rows--;
}

void layout_compute(uint32_t rows, uint32_t cols, const struct layout_claim *claims, size_t n,
                    const struct config *cfg, struct layout_out *out, struct rect *main_area)
{
    for (size_t i = 0; i < n; i++)
        out[i] = (struct layout_out){ZERO, false};
    *main_area = ZERO;

    bool *abs = calloc(rows ? rows : 1, sizeof *abs);
    size_t *idx = malloc((n ? n : 1) * sizeof *idx);
    if (!abs || !idx) {
        free(abs);
        free(idx);
        return;
    }

    /* 1. absolute rows */
    for (size_t i = 0; i < n; i++) {
        uint32_t r;
        if (claims[i].spec.kind != AXON_REGION_ROW || !phys_row(&claims[i], rows, &r))
            continue;
        size_t w = row_winner(rows, claims, n, cfg, r);
        abs[r] = true;
        if (w == i) {
            out[i].rect = (struct rect){r, 0, 1, cols};
        } else {
            out[i].lost = true;
            if (seen_add(claims[i].owner, claims[i].spec.row))
                diag_add("%s row %d lost to %s", claims[i].owner, (int)claims[i].spec.row,
                         claims[w].owner);
        }
    }

    /* 2. edge strips */
    size_t ne = 0;
    for (size_t i = 0; i < n; i++)
        if (claims[i].spec.kind == AXON_REGION_EDGE)
            idx[ne++] = i;
    sort_claims = claims;
    qsort(idx, ne, sizeof *idx, cmp_idx);

    struct rect R = {0, 0, rows, cols};
    for (size_t k = 0; k < ne; k++) {
        const struct layout_claim *c = &claims[idx[k]];
        struct rect *o = &out[idx[k]].rect;
        trim(&R, abs);
        if (R.rows == 0 || R.cols == 0 || c->spec.thickness == 0)
            continue;
        switch (c->spec.edge) {
        case AXON_EDGE_TOP:
        case AXON_EDGE_BOTTOM: {
            bool top = c->spec.edge == AXON_EDGE_TOP;
            uint32_t avail = 0;
            while (avail < R.rows && !abs[top ? R.row + avail : R.row + R.rows - 1 - avail])
                avail++;
            uint32_t take = c->spec.thickness < avail ? c->spec.thickness : avail;
            if (take == 0)
                break;
            if (top) {
                *o = (struct rect){R.row, R.col, take, R.cols};
                R.row += take;
            } else {
                *o = (struct rect){R.row + R.rows - take, R.col, take, R.cols};
            }
            R.rows -= take;
            break;
        }
        case AXON_EDGE_LEFT:
        case AXON_EDGE_RIGHT: {
            uint32_t take = c->spec.thickness < R.cols ? c->spec.thickness : R.cols;
            if (c->spec.edge == AXON_EDGE_LEFT) {
                *o = (struct rect){R.row, R.col, R.rows, take};
                R.col += take;
            } else {
                *o = (struct rect){R.row, R.col + R.cols - take, R.rows, take};
            }
            R.cols -= take;
            break;
        }
        default:
            break;
        }
    }

    /* 3. main area: largest band of rows free of absolute rows */
    trim(&R, abs);
    if (R.rows > 0 && R.cols > 0) {
        uint32_t best_start = 0, best_len = 0, start = 0, len = 0;
        for (uint32_t r = R.row; r < R.row + R.rows; r++) {
            if (abs[r]) {
                len = 0;
                continue;
            }
            if (len == 0)
                start = r;
            len++;
            if (len > best_len) {
                best_len = len;
                best_start = start;
            }
        }
        if (best_len > 0)
            *main_area = (struct rect){best_start, R.col, best_len, R.cols};
    }

    free(abs);
    free(idx);
}

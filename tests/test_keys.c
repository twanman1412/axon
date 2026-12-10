#include "test.h"

#include <stdlib.h>

#include "keys.h"

static size_t feed_str(struct keydec *d, const char *s, struct axon_key_event *out, size_t cap)
{
    return keydec_feed(d, (const unsigned char *)s, strlen(s), out, cap);
}

TEST(keys_ascii)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "hj", e, 8), 2);
    CHECK_INT(e[0].code, AXON_KEY_CHAR);
    CHECK_INT(e[0].codepoint, 'h');
    CHECK_INT(e[0].mods, 0);
    CHECK_INT(e[1].codepoint, 'j');
    CHECK(!keydec_pending(&d));
    keydec_free(&d);
}

TEST(keys_utf8)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "\xc3\xa9", e, 8), 1);
    CHECK_INT(e[0].code, AXON_KEY_CHAR);
    CHECK_INT(e[0].codepoint, 0xE9);
    keydec_free(&d);
}

TEST(keys_ctrl_c)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "\x03", e, 8), 1);
    CHECK_INT(e[0].code, AXON_KEY_CHAR);
    CHECK_INT(e[0].codepoint, 'c');
    CHECK_INT(e[0].mods, AXON_MOD_CTRL);
    CHECK_INT(feed_str(&d, "\x01\x08\x09\x0a\x0d\x7f", e, 8), 6);
    CHECK_INT(e[0].codepoint, 'a');
    CHECK_INT(e[1].code, AXON_KEY_BACKSPACE);
    CHECK_INT(e[2].code, AXON_KEY_TAB);
    CHECK_INT(e[3].code, AXON_KEY_ENTER);
    CHECK_INT(e[4].code, AXON_KEY_ENTER);
    CHECK_INT(e[5].code, AXON_KEY_BACKSPACE);
    CHECK_INT(e[5].codepoint, 0);
    CHECK_INT(keydec_feed(&d, (const unsigned char *)"", 1, e, 8), 1);
    CHECK_INT(e[0].codepoint, ' ');
    CHECK_INT(e[0].mods, AXON_MOD_CTRL);
    keydec_free(&d);
}

TEST(keys_arrows)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "\x1b[A\x1b[B\x1b[C\x1b[D", e, 8), 4);
    CHECK_INT(e[0].code, AXON_KEY_UP);
    CHECK_INT(e[1].code, AXON_KEY_DOWN);
    CHECK_INT(e[2].code, AXON_KEY_RIGHT);
    CHECK_INT(e[3].code, AXON_KEY_LEFT);
    CHECK_INT(e[0].codepoint, 0);
    CHECK_INT(feed_str(&d, "\x1bOA\x1bOH\x1bOF\x1b[H\x1b[F", e, 8), 5);
    CHECK_INT(e[0].code, AXON_KEY_UP);
    CHECK_INT(e[1].code, AXON_KEY_HOME);
    CHECK_INT(e[2].code, AXON_KEY_END);
    CHECK_INT(e[3].code, AXON_KEY_HOME);
    CHECK_INT(e[4].code, AXON_KEY_END);
    CHECK_INT(feed_str(&d, "\x1b[1~\x1b[7~\x1b[4~\x1b[8~\x1b[5~\x1b[6~\x1b[3~", e, 8), 7);
    CHECK_INT(e[0].code, AXON_KEY_HOME);
    CHECK_INT(e[1].code, AXON_KEY_HOME);
    CHECK_INT(e[2].code, AXON_KEY_END);
    CHECK_INT(e[3].code, AXON_KEY_END);
    CHECK_INT(e[4].code, AXON_KEY_PAGE_UP);
    CHECK_INT(e[5].code, AXON_KEY_PAGE_DOWN);
    CHECK_INT(e[6].code, AXON_KEY_DELETE);
    keydec_free(&d);
}

TEST(keys_ctrl_right)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "\x1b[1;5C", e, 8), 1);
    CHECK_INT(e[0].code, AXON_KEY_RIGHT);
    CHECK_INT(e[0].mods, AXON_MOD_CTRL);
    CHECK_INT(feed_str(&d, "\x1b[3;4~", e, 8), 1);
    CHECK_INT(e[0].code, AXON_KEY_DELETE);
    CHECK_INT(e[0].mods, AXON_MOD_SHIFT | AXON_MOD_ALT);
    keydec_free(&d);
}

TEST(keys_alt_x)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "\x1bx", e, 8), 1);
    CHECK_INT(e[0].code, AXON_KEY_CHAR);
    CHECK_INT(e[0].codepoint, 'x');
    CHECK_INT(e[0].mods, AXON_MOD_ALT);
    keydec_free(&d);
}

TEST(keys_lone_esc)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "\x1b", e, 8), 0);
    CHECK(keydec_pending(&d));
    CHECK_INT(keydec_flush(&d, e, 8), 1);
    CHECK_INT(e[0].code, AXON_KEY_ESC);
    CHECK(!keydec_pending(&d));
    CHECK_INT(keydec_flush(&d, e, 8), 0);
    keydec_free(&d);
}

TEST(keys_flush_partial)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "\x1b[", e, 8), 0);
    CHECK(keydec_pending(&d));
    CHECK_INT(keydec_flush(&d, e, 8), 1);
    CHECK_INT(e[0].code, AXON_KEY_CHAR);
    CHECK_INT(e[0].codepoint, '[');
    CHECK_INT(e[0].mods, AXON_MOD_ALT);
    CHECK(!keydec_pending(&d));
    CHECK_INT(feed_str(&d, "\xe2\x82", e, 8), 0);
    CHECK_INT(keydec_flush(&d, e, 8), 1);
    CHECK_INT(e[0].codepoint, 0xFFFD);
    CHECK(!keydec_pending(&d));
    keydec_free(&d);
}

TEST(keys_split_csi)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    const unsigned char seq[] = {0x1b, '[', '5', '~'};
    size_t total = 0;
    for (size_t i = 0; i < sizeof seq; i++) {
        size_t n = keydec_feed(&d, &seq[i], 1, e + total, 8 - total);
        total += n;
    }
    CHECK_INT(total, 1);
    CHECK_INT(e[0].code, AXON_KEY_PAGE_UP);
    CHECK(!keydec_pending(&d));
    keydec_free(&d);
}

TEST(keys_split_utf8)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    const unsigned char seq[] = {0xE2, 0x82, 0xAC};
    size_t total = 0;
    for (size_t i = 0; i < sizeof seq; i++)
        total += keydec_feed(&d, &seq[i], 1, e + total, 8 - total);
    CHECK_INT(total, 1);
    CHECK_INT(e[0].code, AXON_KEY_CHAR);
    CHECK_INT(e[0].codepoint, 0x20AC);
    keydec_free(&d);
}

TEST(keys_unknown_csi_dropped)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "\x1b[99zq", e, 8), 1);
    CHECK_INT(e[0].code, AXON_KEY_CHAR);
    CHECK_INT(e[0].codepoint, 'q');
    CHECK_INT(e[0].mods, 0);
    keydec_free(&d);
}

TEST(keys_invalid_utf8)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "\xff", e, 8), 1);
    CHECK_INT(e[0].code, AXON_KEY_CHAR);
    CHECK_INT(e[0].codepoint, 0xFFFD);
    CHECK_INT(feed_str(&d, "\xc3q", e, 8), 2); /* bad continuation */
    CHECK_INT(e[0].codepoint, 0xFFFD);
    CHECK_INT(e[1].codepoint, 'q');
    CHECK_INT(feed_str(&d, "\xc0\x80", e, 8), 2); /* overlong */
    CHECK_INT(e[0].codepoint, 0xFFFD);
    CHECK_INT(e[1].codepoint, 0xFFFD);
    keydec_free(&d);
}

TEST(keys_paste_burst)
{
    struct keydec d = {0};
    struct axon_key_event e[64];
    unsigned char big[1000];
    memset(big, 'a', sizeof big);
    size_t n = keydec_feed(&d, big, sizeof big, e, 64);
    CHECK_INT(n, 64);
    size_t total = n;
    CHECK(keydec_pending(&d));
    while (keydec_pending(&d)) {
        n = keydec_feed(&d, NULL, 0, e, 64);
        CHECK(n > 0);
        if (n == 0)
            break;
        total += n;
    }
    CHECK_INT(total, 1000);
    CHECK_INT(e[0].codepoint, 'a');
    keydec_free(&d);
}

TEST(keys_esc_esc)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    CHECK_INT(feed_str(&d, "\x1b\x1b", e, 8), 1);
    CHECK_INT(e[0].code, AXON_KEY_ESC);
    CHECK_INT(e[0].mods, AXON_MOD_ALT);
    CHECK(!keydec_pending(&d));
    keydec_free(&d);
}

TEST(keys_alt_arrow)
{
    struct keydec d = {0};
    struct axon_key_event e[8];
    /* ESC ESC resolves at once; the rest is then plain input. */
    CHECK_INT(feed_str(&d, "\x1b\x1b[A", e, 8), 3);
    CHECK_INT(e[0].code, AXON_KEY_ESC);
    CHECK_INT(e[0].mods, AXON_MOD_ALT);
    CHECK_INT(e[1].codepoint, '[');
    CHECK_INT(e[2].codepoint, 'A');
    keydec_free(&d);
}

TEST(keys_esc_run_no_crash)
{
    struct keydec d = {0};
    struct axon_key_event e[64];
    size_t len = 1000000;
    unsigned char *big = malloc(len);
    CHECK(big != NULL);
    if (!big)
        return;
    memset(big, 0x1b, len);
    size_t total = keydec_feed(&d, big, len, e, 64);
    while (keydec_pending(&d)) {
        size_t n = keydec_feed(&d, NULL, 0, e, 64);
        if (n == 0)
            break;
        total += n;
    }
    CHECK_INT(total, 500000);
    CHECK_INT(e[0].code, AXON_KEY_ESC);
    CHECK_INT(e[0].mods, AXON_MOD_ALT);
    free(big);
    keydec_free(&d);
}

int main(void)
{
    RUN(keys_ascii);
    RUN(keys_utf8);
    RUN(keys_ctrl_c);
    RUN(keys_arrows);
    RUN(keys_ctrl_right);
    RUN(keys_alt_x);
    RUN(keys_lone_esc);
    RUN(keys_flush_partial);
    RUN(keys_split_csi);
    RUN(keys_split_utf8);
    RUN(keys_unknown_csi_dropped);
    RUN(keys_invalid_utf8);
    RUN(keys_paste_burst);
    RUN(keys_esc_esc);
    RUN(keys_alt_arrow);
    RUN(keys_esc_run_no_crash);
    return TEST_EXIT();
}

#include "mode/mode_logic.h"
#include "test.h"

TEST(mode_name_validity) {
    CHECK(mode_name_valid("normal"));
    CHECK(mode_name_valid("visual-line"));
    CHECK(mode_name_valid("op_pending2"));
    CHECK(mode_name_valid("abcdefghijklmnopqrstuvwxyz01234")); /* 31 bytes */
    CHECK(!mode_name_valid("abcdefghijklmnopqrstuvwxyz012345")); /* 32 bytes */
    CHECK(!mode_name_valid(""));
    CHECK(!mode_name_valid(NULL));
    CHECK(!mode_name_valid("a.b"));
    CHECK(!mode_name_valid("Normal"));
    CHECK(!mode_name_valid("in sert"));
}

TEST(mode_key_event_name) {
    char buf[MODE_KEY_EVENT_MAX] = "untouched";
    CHECK(mode_key_event(buf, "insert"));
    CHECK_STR(buf, AXON_MODE_KEY_EVENT("insert"));
    CHECK(mode_key_event(buf, "abcdefghijklmnopqrstuvwxyz01234"));
    CHECK_STR(buf, "mode.abcdefghijklmnopqrstuvwxyz01234.key");
    strcpy(buf, "untouched");
    CHECK(!mode_key_event(buf, "a.b"));
    CHECK_STR(buf, "untouched");
}

TEST(mode_trim_args) {
    char out[AXON_MODE_NAME_MAX + 1];
    CHECK(mode_trim(out, "  insert\t "));
    CHECK_STR(out, "insert");
    CHECK(mode_trim(out, ""));
    CHECK_STR(out, "");
    CHECK(!mode_trim(out, NULL));
    CHECK(!mode_trim(out, "abcdefghijklmnopqrstuvwxyz012345"));
    CHECK(mode_trim(out, " abcdefghijklmnopqrstuvwxyz01234 "));
}

int main(void) {
    RUN(mode_name_validity);
    RUN(mode_key_event_name);
    RUN(mode_trim_args);
    return TEST_EXIT();
}

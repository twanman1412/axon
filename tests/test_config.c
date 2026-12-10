#include "config.h"
#include "diag.h"
#include "test.h"

TEST(config_basic) {
    struct config *c = config_parse("[plugin.statusline]\npriority = 10 ; comment\n"
                                    "# full comment\n[conflicts]\nrow.-1=tabline\n");
    CHECK(c != NULL);
    CHECK_STR(config_get(c, "plugin.statusline", "priority"), "10");
    CHECK_STR(config_get(c, "conflicts", "row.-1"), "tabline");
    CHECK(config_get(c, "conflicts", "missing") == NULL);
    CHECK(config_get(c, "nosection", "priority") == NULL);
    config_free(c);
}

TEST(config_duplicates_override) {
    struct config *c = config_parse("[a]\nk=1\nk=2\n");
    CHECK_STR(config_get(c, "a", "k"), "2");
    config_free(c);
}

TEST(config_hash_inside_value) {
    struct config *c = config_parse("[a]\nk = a#b ;c\n");
    CHECK_STR(config_get(c, "a", "k"), "a#b");
    config_free(c);
}

TEST(config_malformed_line) {
    diag_reset();
    struct config *c = config_parse("[a]\nnot a pair\nk=v\n");
    CHECK_STR(config_get(c, "a", "k"), "v");
    CHECK_INT(diag_count(), 1);
    CHECK_STR(diag_get(0), "config line 2: expected key = value");
    config_free(c);
    diag_reset();
}

TEST(config_missing_file) {
    diag_reset();
    struct config *c = config_load("/nonexistent");
    CHECK(c != NULL);
    CHECK(config_get(c, "a", "k") == NULL);
    CHECK_INT(diag_count(), 0);
    config_free(c);
}

int main(void) {
    RUN(config_basic);
    RUN(config_duplicates_override);
    RUN(config_hash_inside_value);
    RUN(config_malformed_line);
    RUN(config_missing_file);
    return TEST_EXIT();
}

#ifndef AXON_TEST_H
#define AXON_TEST_H

#include <stdio.h>
#include <string.h>

static int test_failures = 0;

#define TEST(name) static void name(void)

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__,   \
                    #cond);                                                    \
            test_failures++;                                                   \
        }                                                                      \
    } while (0)

#define CHECK_INT(a, b)                                                        \
    do {                                                                       \
        long long a_ = (long long)(a), b_ = (long long)(b);                    \
        if (a_ != b_) {                                                        \
            fprintf(stderr, "%s:%d: CHECK_INT failed: %s == %lld, %s == %lld\n",\
                    __FILE__, __LINE__, #a, a_, #b, b_);                       \
            test_failures++;                                                   \
        }                                                                      \
    } while (0)

#define CHECK_STR(a, b)                                                        \
    do {                                                                       \
        const char *a_ = (a), *b_ = (b);                                       \
        if (a_ == NULL || b_ == NULL ? a_ != b_ : strcmp(a_, b_) != 0) {       \
            fprintf(stderr, "%s:%d: CHECK_STR failed: \"%s\" != \"%s\"\n",     \
                    __FILE__, __LINE__, a_ ? a_ : "(null)",                    \
                    b_ ? b_ : "(null)");                                       \
            test_failures++;                                                   \
        }                                                                      \
    } while (0)

#define CHECK_MEM(a, alen, b, blen)                                            \
    do {                                                                       \
        size_t alen_ = (size_t)(alen), blen_ = (size_t)(blen);                 \
        if (alen_ != blen_ || (alen_ > 0 && memcmp((a), (b), alen_) != 0)) {   \
            fprintf(stderr, "%s:%d: CHECK_MEM failed: %s (%zu bytes) != %s (%zu bytes)\n",\
                    __FILE__, __LINE__, #a, alen_, #b, blen_);                 \
            test_failures++;                                                   \
        }                                                                      \
    } while (0)

#define RUN(name) name()

#define TEST_EXIT() (test_failures ? 1 : 0)

#endif

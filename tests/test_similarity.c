#include "similarity.h"

#include <stdio.h>
#include <stdlib.h>

typedef struct {
    const char *a;
    const char *b;
    SimilarityType expected;
} TestCase;

int main(void)
{
    const TestCase cases[] = {
        {"end.c", "end.c", SIM_EXACT},
        {"end.c", "end_final.c", SIM_SUFFIX},
        {"end_final.c", "end.c", SIM_SUFFIX},
        {"end.c", "end_v1.c", SIM_SUFFIX},
        {"end.c", "end_v12.c", SIM_SUFFIX},
        {"end_v1.c", "end_v2.c", SIM_SUFFIX},
        {"end.c", "end_final_v2.c", SIM_SUFFIX},
        {"end_v2_final.c", "end.c", SIM_SUFFIX},

        {"end.c", "endd.c", SIM_ONE_EDIT},
        {"endd.c", "end.c", SIM_ONE_EDIT},
        {"end.c", "and.c", SIM_ONE_EDIT},
        {"end.c", "en.c", SIM_ONE_EDIT},
        {"end.c", "xend.c", SIM_ONE_EDIT},
        {"end_final.c", "end_fina.c", SIM_ONE_EDIT},

        {"end.c", "hello.c", SIM_NONE},
        {"end.c", "end.h", SIM_NONE},
        {"end.c", "end.C", SIM_NONE},
        {"ab.c", "ba.c", SIM_NONE},
        {"end.c", "end_v.c", SIM_NONE},
        {"end.c", "end_v1x.c", SIM_NONE},
        {"end.c", "end_finally.c", SIM_NONE},
        {"end.c", "end_FINAL.c", SIM_NONE},
        {"end.c", "other_final.c", SIM_NONE},

        {"", "end.c", SIM_NONE},
        {NULL, "end.c", SIM_NONE},
        {"end.c", NULL, SIM_NONE},
        {"sub/end.c", "end.c", SIM_NONE}
    };

    size_t total = sizeof(cases) / sizeof(cases[0]);
    size_t passed = 0;

    for (size_t i = 0; i < total; i++) {
        SimilarityType actual =
            compare_names(cases[i].a, cases[i].b);

        if (actual == cases[i].expected) {
            passed++;
        } else {
            printf("실패: %s / %s\n",
                   cases[i].a ? cases[i].a : "(NULL)",
                   cases[i].b ? cases[i].b : "(NULL)");
            printf("  예상: %s, 실제: %s\n",
                   similarity_label(cases[i].expected),
                   similarity_label(actual));
        }
    }

    printf("이름 비교 검사: %zu/%zu 통과\n", passed, total);
    return passed == total ? EXIT_SUCCESS : EXIT_FAILURE;
}

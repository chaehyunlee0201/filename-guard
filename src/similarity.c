#include "similarity.h"

#include <stddef.h>
#include <string.h>

/* 확장자 시작 위치. 확장자가 없으면 문자열 끝을 반환 */
static const char *extension_start(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot != NULL ? dot : name + strlen(name);
}

/* 문자열을 수정하지 않고 접미사를 제외한 길이만 구함 */
static size_t base_length(const char *name, size_t length)
{
    for (;;) {
        if (length > 6 &&
            memcmp(name + length - 6, "_final", 6) == 0) {
            length -= 6;
            continue;
        }

        size_t digit_start = length;

        while (digit_start > 0 &&
               name[digit_start - 1] >= '0' &&
               name[digit_start - 1] <= '9') {
            digit_start--;
        }

        if (digit_start < length &&
            digit_start > 2 &&
            name[digit_start - 2] == '_' &&
            name[digit_start - 1] == 'v') {
            length = digit_start - 2;
            continue;
        }

        return length;
    }
}

/* 확장자를 제외한 두 이름이 한 번의 편집으로 같아지는지 확인 */
static int one_edit_apart(const char *a, size_t a_len,
                          const char *b, size_t b_len)
{
    if (a_len > b_len) {
        const char *temp_name = a;
        a = b;
        b = temp_name;

        size_t temp_len = a_len;
        a_len = b_len;
        b_len = temp_len;
    }

    if (b_len - a_len > 1)
        return 0;

    size_t i = 0;
    size_t j = 0;
    int edits = 0;

    while (i < a_len && j < b_len) {
        if (a[i] == b[j]) {
            i++;
            j++;
            continue;
        }

        if (++edits > 1)
            return 0;

        if (a_len == b_len)
            i++;

        j++;
    }

    if (i < a_len || j < b_len)
        edits++;

    return edits == 1;
}

SimilarityType compare_names(const char *a, const char *b)
{
    if (a == NULL || b == NULL ||
        a[0] == '\0' || b[0] == '\0')
        return SIM_NONE;

    /* 이 함수에는 전체 경로가 아닌 파일 이름만 전달 */
    if (strchr(a, '/') != NULL || strchr(b, '/') != NULL)
        return SIM_NONE;

    if (strcmp(a, b) == 0)
        return SIM_EXACT;

    const char *a_ext = extension_start(a);
    const char *b_ext = extension_start(b);

    if (strcmp(a_ext, b_ext) != 0)
        return SIM_NONE;

    size_t a_len = (size_t)(a_ext - a);
    size_t b_len = (size_t)(b_ext - b);
    size_t a_base = base_length(a, a_len);
    size_t b_base = base_length(b, b_len);

    if ((a_base != a_len || b_base != b_len) &&
        a_base == b_base &&
        memcmp(a, b, a_base) == 0) {
        return SIM_SUFFIX;
    }

    if (one_edit_apart(a, a_len, b, b_len))
        return SIM_ONE_EDIT;

    return SIM_NONE;
}

const char *similarity_label(SimilarityType type)
{
    switch (type) {
    case SIM_EXACT:
        return "동일 이름";
    case SIM_SUFFIX:
        return "접미사 차이";
    case SIM_ONE_EDIT:
        return "한 글자 차이";
    case SIM_NONE:
        return "관련 없음";
    default:
        return "알 수 없는 결과";
    }
}

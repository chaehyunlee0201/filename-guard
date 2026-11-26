
#include "visualization.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 특정 파일의 후속 파일을 재귀적으로 출력 */
static int print_children(const RelationList *list,
                          const char *parent,
                          const char *prefix,
                          const char **visited,
                          size_t depth,
                          FILE *output)
{
    for (size_t i = 0; i < depth; i++) {
        if (strcmp(visited[i], parent) == 0) {
            return fprintf(output, "%s[순환 관계]\n", prefix) < 0
                   ? -1 : 0;
        }
    }

    visited[depth] = parent;

    size_t child_count = 0;
    for (size_t i = 0; i < list->count; i++) {
        if (strcmp(list->items[i].source, parent) == 0)
            child_count++;
    }

    size_t printed = 0;

    for (size_t i = 0; i < list->count; i++) {
        if (strcmp(list->items[i].source, parent) != 0)
            continue;

        printed++;
        int last = (printed == child_count);
        const char *child = list->items[i].target;

        if (fprintf(output, "%s%s%s\n",
                    prefix,
                    last ? "└── " : "├── ",
                    child) < 0)
            return -1;

        
	const char *branch = last ? "    " : "│   ";
	size_t length = strlen(prefix) + strlen(branch) + 1;

	char *next_prefix = malloc(length);
	if (next_prefix == NULL)
	    return -1;

	snprintf(next_prefix, length, "%s%s", prefix, branch);

        int result = print_children(list, child, next_prefix,
                                    visited, depth + 1, output);
        free(next_prefix);

        if (result == -1)
            return -1;
    }

    return 0;
}

int visualization_print_relations(const RelationList *list, FILE *output)
{
    if (list == NULL || output == NULL ||
        list->count > list->capacity ||
        (list->count > 0 && list->items == NULL)) {
        errno = EINVAL;
        return -1;
    }

    if (fprintf(output, "\n=== 파일 관계도 ===\n") < 0)
        return -1;

    if (list->count == 0)
        return fprintf(output, "저장된 파일 관계가 없습니다.\n") < 0
               ? -1 : 0;

    const char **visited = calloc(list->count + 1, sizeof(*visited));
    if (visited == NULL)
        return -1;

    int result = 0;
    size_t roots = 0;

    for (size_t i = 0; i < list->count; i++) {
        const char *source = list->items[i].source;
        int is_root = 1;

        for (size_t j = 0; j < list->count; j++) {
            if (strcmp(list->items[j].target, source) == 0) {
                is_root = 0;
                break;
            }
        }

        if (!is_root)
            continue;

        /* 동일한 시작 파일을 중복 출력하지 않음 */
        int already_printed = 0;
        for (size_t j = 0; j < i; j++) {
            if (strcmp(list->items[j].source, source) == 0) {
                already_printed = 1;
                break;
            }
        }

        if (already_printed)
            continue;

        roots++;

        if (fprintf(output, "\n%s\n", source) < 0 ||
            print_children(list, source, "", visited, 0,
                           output) == -1) {
            result = -1;
            break;
        }
    }

    if (result == 0 && roots == 0) {
        if (fprintf(output,
                    "시작 파일이 없는 순환 관계가 존재합니다.\n") < 0)
            result = -1;
    }

    free(visited);
    return result;
}

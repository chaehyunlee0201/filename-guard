#define _XOPEN_SOURCE 700

#include "visualization.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define RELATION_DEPTH_LIMIT 128

static int print_file(const char *path, FILE *output)
{
    struct stat info;
    const char *label = "";

    if (lstat(path, &info) == -1) {
        label = errno == ENOENT || errno == ENOTDIR ?
                " [삭제됨]" : " [상태 확인 실패]";
    } else if (!S_ISREG(info.st_mode)) {
        label = " [일반 파일 아님]";
    }

    return fprintf(output, "%s%s\n", path, label) < 0 ? -1 : 0;
}

/* printed는 출력한 연결, ancestors는 현재 탐색 경로를 기록한다. */
static int print_children(const RelationList *list, const char *parent,
                          const char *prefix, const char **ancestors,
                          size_t depth, unsigned char *printed,
                          FILE *output)
{
    for (size_t i = 0; i < depth; i++) {
        if (strcmp(ancestors[i], parent) == 0)
            return fprintf(output, "%s[순환 관계]\n", prefix) < 0 ? -1 : 0;
    }

    if (depth == RELATION_DEPTH_LIMIT) {
        fprintf(output, "%s[관계 깊이 제한: %d]\n",
                prefix, RELATION_DEPTH_LIMIT);
        errno = EOVERFLOW;
        return -1;
    }

    ancestors[depth] = parent;
    size_t total = 0;
    size_t remaining = 0;

    for (size_t i = 0; i < list->count; i++) {
        if (strcmp(list->items[i].source, parent) == 0) {
            total++;
            if (!printed[i])
                remaining++;
        }
    }

    if (total > 0 && remaining == 0)
        return fprintf(output, "%s[후속 관계는 앞서 표시]\n", prefix) < 0
               ? -1 : 0;

    for (size_t i = 0; i < list->count; i++) {
        if (printed[i] || strcmp(list->items[i].source, parent) != 0)
            continue;

        int last = --remaining == 0;
        const char *branch = last ? "    " : "│   ";
        size_t length = strlen(prefix) + strlen(branch) + 1;
        char *next_prefix = malloc(length);
        if (next_prefix == NULL)
            return -1;

        snprintf(next_prefix, length, "%s%s", prefix, branch);
        printed[i] = 1;

        int status = -1;
        if (fprintf(output, "%s%s", prefix, last ? "└── " : "├── ") >= 0 &&
            print_file(list->items[i].target, output) == 0) {
            status = print_children(list, list->items[i].target,
                                    next_prefix, ancestors, depth + 1,
                                    printed, output);
        }

        int saved_errno = errno;
        free(next_prefix);
        errno = saved_errno;
        if (status == -1)
            return -1;
    }

    return 0;
}

int visualization_print_relations(const RelationList *list, FILE *output)
{
    if (list == NULL || output == NULL || list->count > list->capacity ||
        (list->count > 0 && list->items == NULL)) {
        errno = EINVAL;
        return -1;
    }

    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].source == NULL || list->items[i].target == NULL ||
            list->items[i].source[0] == '\0' || list->items[i].target[0] == '\0') {
            errno = EINVAL;
            return -1;
        }
    }

    if (fprintf(output, "\n=== 파일 관계도 ===\n") < 0)
        return -1;

    if (list->count == 0)
        return fprintf(output, "저장된 파일 관계가 없습니다.\n") < 0 ? -1 : 0;

    unsigned char *printed = calloc(list->count, sizeof(*printed));
    if (printed == NULL)
        return -1;

    const char *ancestors[RELATION_DEPTH_LIMIT];
    int status = 0;

    /* 원본에 해당하는 시작 파일부터 출력한다. */
    for (size_t i = 0; i < list->count; i++) {
        if (printed[i])
            continue;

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

        if (fputc('\n', output) == EOF || print_file(source, output) == -1 ||
            print_children(list, source, "", ancestors, 0, printed, output) == -1) {
            status = -1;
            goto finish;
        }
    }

    /* 시작 파일이 없는 순환 연결도 빠짐없이 출력한다. */
    for (size_t i = 0; i < list->count; i++) {
        if (printed[i])
            continue;

        if (fprintf(output, "\n[시작 파일이 없는 연결]\n") < 0 ||
            print_file(list->items[i].source, output) == -1 ||
            print_children(list, list->items[i].source, "", ancestors, 0,
                           printed, output) == -1) {
            status = -1;
            goto finish;
        }
    }

finish:
    {
        int saved_errno = errno;
        free(printed);
        errno = saved_errno;
        return status;
    }
}


#define _XOPEN_SOURCE 700

#include "visualization.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* 하위 폴더까지 재귀적으로 출력 */
static int print_directory(const char *path,
                           const char *prefix,
                           FILE *output)
{
    DIR *dir = opendir(path);
    if (dir == NULL)
        return -1;

    struct dirent *entry;
    char **names = NULL;
    size_t count = 0;
    size_t capacity = 0;
    int result = -1;

    /* 폴더 안의 항목 이름 수집 */
    errno = 0;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0 ||
            strcmp(entry->d_name, ".git") == 0)
            continue;

        if (count == capacity) {
            size_t new_capacity = capacity ? capacity * 2 : 16;
            char **temp = realloc(names,
                                  new_capacity * sizeof(*names));
            if (temp == NULL)
                goto cleanup;

            names = temp;
            capacity = new_capacity;
        }

        names[count] = strdup(entry->d_name);
        if (names[count] == NULL)
            goto cleanup;

        count++;
        errno = 0;
    }

    if (errno != 0)
        goto cleanup;

    /* 각 항목을 트리 형태로 출력 */
    for (size_t i = 0; i < count; i++) {
        size_t length = strlen(path) + strlen(names[i]) + 2;
        char *full_path = malloc(length);
        if (full_path == NULL)
            goto cleanup;

        snprintf(full_path, length, "%s/%s", path, names[i]);

        struct stat info;
        int is_directory =
            lstat(full_path, &info) == 0 &&
            S_ISDIR(info.st_mode);

        int is_last = (i == count - 1);

        if (fprintf(output, "%s%s%s%s\n",
                    prefix,
                    is_last ? "└── " : "├── ",
                    names[i],
                    is_directory ? "/" : "") < 0) {
            free(full_path);
            goto cleanup;
        }

        if (is_directory) {
            const char *branch = is_last ? "    " : "│   ";
            size_t prefix_length = strlen(prefix) + strlen(branch) + 1;
            char *next_prefix = malloc(prefix_length);
            if (next_prefix == NULL) {
                free(full_path);
                goto cleanup;
            }

            snprintf(next_prefix, prefix_length, "%s%s",
                     prefix, branch);

            if (print_directory(full_path, next_prefix,
                                output) == -1) {
                free(next_prefix);
                free(full_path);
                goto cleanup;
            }

            free(next_prefix);
        }

        free(full_path);
    }

    result = 0;

cleanup:
    for (size_t i = 0; i < count; i++)
        free(names[i]);

    free(names);
    closedir(dir);
    return result;
}

int visualization_print_tree(const char *directory, FILE *output)
{
    if (directory == NULL || output == NULL) {
        errno = EINVAL;
        return -1;
    }

    if (fprintf(output, "%s/\n", directory) < 0)
        return -1;

    return print_directory(directory, "", output);
}

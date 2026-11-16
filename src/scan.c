#define _XOPEN_SOURCE 700

#include "scan.h"

#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* 지나치게 깊은 폴더 구조에서 재귀 호출이 계속되는 것을 제한 */
#define MAX_SCAN_DEPTH 128

void file_list_init(FileList *list)
{
    *list = (FileList){0};
}

void file_list_free(FileList *list)
{
    for (size_t i = 0; i < list->count; i++) {
        free(list->items[i].path);
        free(list->items[i].name);
    }

    free(list->items);
    file_list_init(list);
}

static int is_target_file(const char *name)
{
    const char *ext = strrchr(name, '.');

    return ext != NULL &&
           (strcmp(ext, ".c") == 0 ||
            strcmp(ext, ".h") == 0 ||
            strcmp(ext, ".txt") == 0);
}

static char *join_path(const char *dir, const char *name)
{
    size_t a = strlen(dir);
    size_t b = strlen(name);
    int need_slash = a > 0 && dir[a - 1] != '/';

    if (a > SIZE_MAX - 2 || b > SIZE_MAX - a - 2) {
        errno = ENAMETOOLONG;
        return NULL;
    }

    char *path = malloc(a + b + 2);
    if (path == NULL)
        return NULL;

    memcpy(path, dir, a);
    if (need_slash)
        path[a++] = '/';

    memcpy(path + a, name, b + 1);
    return path;
}

static int append_file(FileList *list,
                       const char *path, const char *name)
{
    if (list->count == list->capacity) {
        size_t max = SIZE_MAX / sizeof(*list->items);

        if (list->capacity > max / 2) {
            errno = ENOMEM;
            return -1;
        }

        size_t capacity = list->capacity ?
                          list->capacity * 2 : 64;

        if (capacity > max) {
            errno = ENOMEM;
            return -1;
        }

        FileEntry *items = realloc(
            list->items, capacity * sizeof(*items));

        if (items == NULL)
            return -1;

        list->items = items;
        list->capacity = capacity;
    }

    char *saved_path = strdup(path);
    if (saved_path == NULL)
        return -1;

    char *saved_name = strdup(name);
    if (saved_name == NULL) {
        int saved_errno = errno;
        free(saved_path);
        errno = saved_errno;
        return -1;
    }

    list->items[list->count++] = (FileEntry){
        .path = saved_path,
        .name = saved_name
    };

    return 0;
}

static int walk_directory(const char *path,
                          FileList *list, unsigned depth)
{
    if (depth > MAX_SCAN_DEPTH) {
        list->skipped_dirs++;
        return 0;
    }

    DIR *dir = opendir(path);

    if (dir == NULL) {
        /* 시작 폴더를 열 수 없으면 탐색 자체가 실패 */
        if (depth == 0 || errno == ENOMEM)
            return -1;

        list->skipped_dirs++;
        return 0;
    }

    int result = 0;

    for (;;) {
        /* readdir의 정상 종료와 읽기 오류를 구분 */
        errno = 0;
        struct dirent *entry = readdir(dir);

        if (entry == NULL) {
            if (errno != 0)
                result = -1;
            break;
        }

        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0 ||
            strcmp(entry->d_name, ".git") == 0)
            continue;

        char *child = join_path(path, entry->d_name);
        if (child == NULL) {
            result = -1;
            break;
        }

        struct stat info;
        if (lstat(child, &info) == -1) {
            list->skipped_entries++;
            free(child);
            continue;
        }

        if (S_ISDIR(info.st_mode)) {
            result = walk_directory(child, list, depth + 1);
        } else if (S_ISREG(info.st_mode) &&
                   is_target_file(entry->d_name)) {
            result = append_file(list, child, entry->d_name);
        }
        /* 심볼릭 링크와 기타 특수 파일은 수집하지 않음 */

        int saved_errno = errno;
        free(child);
        errno = saved_errno;

        if (result == -1)
            break;
    }

    int saved_errno = errno;
    if (closedir(dir) == -1 && result == 0)
        return -1;

    if (result == -1)
        errno = saved_errno;

    return result;
}

static int compare_paths(const void *left, const void *right)
{
    const FileEntry *a = left;
    const FileEntry *b = right;

    return strcmp(a->path, b->path);
}

int scan_directory(const char *root, FileList *list)
{
    if (root == NULL || root[0] == '\0' || list == NULL) {
        errno = EINVAL;
        return -1;
    }

    /* 기존 목록을 실수로 덮어쓰지 않도록 빈 목록만 허용 */
    if (list->items != NULL ||
        list->count != 0 || list->capacity != 0) {
        errno = EINVAL;
        return -1;
    }

    list->skipped_dirs = 0;
    list->skipped_entries = 0;

    char *absolute_root = realpath(root, NULL);
    if (absolute_root == NULL)
        return -1;

    int result = walk_directory(absolute_root, list, 0);
    int saved_errno = errno;
    free(absolute_root);

    if (result == -1) {
        file_list_free(list);
        errno = saved_errno;
        return -1;
    }

    if (list->count > 1) {
        qsort(list->items, list->count,
              sizeof(*list->items), compare_paths);
    }

    return 0;
}

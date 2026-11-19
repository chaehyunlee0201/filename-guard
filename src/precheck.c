#define _XOPEN_SOURCE 700

#include "precheck.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

void precheck_info_init(PrecheckInfo *info)
{
    *info = (PrecheckInfo){0};
}

void precheck_info_free(PrecheckInfo *info)
{
    candidate_list_free(&info->candidates);
    file_list_free(&info->files);
    free(info->target_path);
    precheck_info_init(info);
}

static int valid_name(const char *name)
{
    if (name == NULL || name[0] == '\0')
        return 0;

    for (const unsigned char *p =
             (const unsigned char *)name; *p != '\0'; p++) {
        if (*p == '/' || *p < 32 || *p == 127)
            return 0;
    }

    const char *ext = strrchr(name, '.');

    if (ext == NULL || ext == name)
        return 0;

    return strcmp(ext, ".c") == 0 ||
           strcmp(ext, ".h") == 0 ||
           strcmp(ext, ".txt") == 0;
}

static char *resolve_directory(const char *path)
{
    char *resolved = realpath(path, NULL);
    if (resolved == NULL)
        return NULL;

    struct stat info;

    if (stat(resolved, &info) == -1) {
        int saved_errno = errno;
        free(resolved);
        errno = saved_errno;
        return NULL;
    }

    if (!S_ISDIR(info.st_mode)) {
        free(resolved);
        errno = ENOTDIR;
        return NULL;
    }

    return resolved;
}

/* 두 경로 모두 realpath로 정리한 절대 경로 */
static int inside_project(const char *root, const char *directory)
{
    if (strcmp(root, "/") == 0)
        return 1;

    size_t length = strlen(root);

    if (strncmp(root, directory, length) != 0)
        return 0;

    return directory[length] == '\0' ||
           directory[length] == '/';
}

static char *make_target_path(const char *directory,
                              const char *name)
{
    size_t dir_len = strlen(directory);
    size_t name_len = strlen(name);
    int slash = dir_len > 0 && directory[dir_len - 1] != '/';

    if (dir_len > SIZE_MAX - 2 ||
        name_len > SIZE_MAX - dir_len - 2) {
        errno = ENAMETOOLONG;
        return NULL;
    }

    char *path = malloc(dir_len + name_len + 2);
    if (path == NULL)
        return NULL;

    memcpy(path, directory, dir_len);

    if (slash)
        path[dir_len++] = '/';

    memcpy(path + dir_len, name, name_len + 1);
    return path;
}

int check_before_create(const char *root,
                        const char *directory,
                        const char *name,
                        PrecheckInfo *info)
{
    if (root == NULL || directory == NULL || info == NULL ||
        root[0] == '\0' || directory[0] == '\0' ||
        !valid_name(name)) {
        errno = EINVAL;
        return -1;
    }

    /* 이전 검사 결과를 해제하지 않은 상태에서는 재사용하지 않음 */
    if (info->target_path != NULL ||
        info->files.items != NULL ||
        info->files.count != 0 ||
        info->files.capacity != 0 ||
        info->candidates.items != NULL ||
        info->candidates.count != 0) {
        errno = EINVAL;
        return -1;
    }

    PrecheckInfo result;
    precheck_info_init(&result);

    char *resolved_root = NULL;
    char *resolved_dir = NULL;

    resolved_root = resolve_directory(root);
    if (resolved_root == NULL)
        goto fail;

    resolved_dir = resolve_directory(directory);
    if (resolved_dir == NULL)
        goto fail;

    if (!inside_project(resolved_root, resolved_dir)) {
        errno = EINVAL;
        goto fail;
    }

    result.target_path = make_target_path(resolved_dir, name);
    if (result.target_path == NULL)
        goto fail;

    struct stat target;

    /* 끊어진 심볼릭 링크도 기존 항목으로 취급 */
    if (lstat(result.target_path, &target) == 0) {
        result.target_exists = 1;
    } else if (errno == ENOENT) {
        result.target_exists = 0;
    } else {
        goto fail;
    }

    if (scan_directory(resolved_root, &result.files) == -1)
        goto fail;

    if (find_candidates(&result.files, name,
                        &result.candidates) == -1)
        goto fail;

    free(resolved_root);
    free(resolved_dir);

    /* 모든 검사가 끝난 뒤에만 결과를 전달 */
    *info = result;
    return 0;

fail:
    {
        int saved_errno = errno;
        free(resolved_root);
        free(resolved_dir);
        precheck_info_free(&result);
        errno = saved_errno;
        return -1;
    }
}

#define _XOPEN_SOURCE 700

#include "relations.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void relation_list_init(RelationList *list)
{
    *list = (RelationList){0};
}

void relation_list_free(RelationList *list)
{
    for (size_t i = 0; i < list->count; i++) {
        free(list->items[i].source);
        free(list->items[i].target);
    }

    free(list->items);
    relation_list_init(list);
}

/* 파일 존재 여부와 관계없이 경로 쌍을 목록에 추가 */
static int append_relation(RelationList *list,
                           const char *source, const char *target)
{
    if (source[0] != '/' || target[0] != '/' ||
        strcmp(source, target) == 0) {
        errno = EINVAL;
        return -1;
    }

    for (size_t i = 0; i < list->count; i++) {
        if (strcmp(list->items[i].source, source) == 0 &&
            strcmp(list->items[i].target, target) == 0)
            return 1;
    }

    if (list->count == list->capacity) {
        size_t max = SIZE_MAX / sizeof(*list->items);

        if (list->capacity > max / 2) {
            errno = ENOMEM;
            return -1;
        }

        size_t capacity = list->capacity ?
                          list->capacity * 2 : 16;

        if (capacity > max) {
            errno = ENOMEM;
            return -1;
        }

        FileRelation *items =
            realloc(list->items, capacity * sizeof(*items));

        if (items == NULL)
            return -1;

        list->items = items;
        list->capacity = capacity;
    }

    char *saved_source = strdup(source);
    if (saved_source == NULL)
        return -1;

    char *saved_target = strdup(target);
    if (saved_target == NULL) {
        int saved_errno = errno;
        free(saved_source);
        errno = saved_errno;
        return -1;
    }

    list->items[list->count++] = (FileRelation){
        .source = saved_source,
        .target = saved_target
    };

    return 0;
}

static char *resolve_regular_path(const char *path)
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

    if (!S_ISREG(info.st_mode)) {
        free(resolved);
        errno = EINVAL;
        return NULL;
    }

    return resolved;
}

int relation_add(RelationList *list,
                 const char *source, const char *target)
{
    if (list == NULL || source == NULL || target == NULL ||
        source[0] == '\0' || target[0] == '\0') {
        errno = EINVAL;
        return -1;
    }

    char *resolved_source = resolve_regular_path(source);
    if (resolved_source == NULL)
        return -1;

    char *resolved_target = resolve_regular_path(target);

    if (resolved_target == NULL) {
        int saved_errno = errno;
        free(resolved_source);
        errno = saved_errno;
        return -1;
    }

    int status =
        append_relation(list, resolved_source, resolved_target);
    int saved_errno = errno;

    free(resolved_source);
    free(resolved_target);
    errno = saved_errno;

    return status;
}

/* 경로에 탭이나 줄바꿈이 있어도 저장 형식이 깨지지 않게 변환 */
static int write_hex(FILE *file, const char *text)
{
    const unsigned char *p = (const unsigned char *)text;

    while (*p != '\0') {
        if (fprintf(file, "%02X", (unsigned int)*p) < 0)
            return -1;
        p++;
    }

    return 0;
}

int relations_save(const char *storage_path,
                   const RelationList *list)
{
    if (storage_path == NULL || storage_path[0] == '\0' ||
        list == NULL || list->count > list->capacity ||
        (list->count > 0 && list->items == NULL)) {
        errno = EINVAL;
        return -1;
    }

    const char suffix[] = ".tmp.XXXXXX";
    size_t length = strlen(storage_path);

    if (length > SIZE_MAX - sizeof(suffix)) {
        errno = ENAMETOOLONG;
        return -1;
    }

    char *temporary = malloc(length + sizeof(suffix));
    if (temporary == NULL)
        return -1;

    memcpy(temporary, storage_path, length);
    memcpy(temporary + length, suffix, sizeof(suffix));

    int fd = mkstemp(temporary);

    if (fd == -1) {
        int saved_errno = errno;
        free(temporary);
        errno = saved_errno;
        return -1;
    }

    FILE *file = fdopen(fd, "w");

    if (file == NULL) {
        int saved_errno = errno;
        close(fd);
        unlink(temporary);
        free(temporary);
        errno = saved_errno;
        return -1;
    }

    int status = -1;

    if (fputs("FILENAME_GUARD_RELATIONS_V1\n", file) == EOF)
        goto finish;

    for (size_t i = 0; i < list->count; i++) {
        const FileRelation *item = &list->items[i];

        if (item->source == NULL || item->target == NULL ||
            item->source[0] != '/' || item->target[0] != '/' ||
            strcmp(item->source, item->target) == 0) {
            errno = EINVAL;
            goto finish;
        }

        if (write_hex(file, item->source) == -1 ||
            fputc('\t', file) == EOF ||
            write_hex(file, item->target) == -1 ||
            fputc('\n', file) == EOF)
            goto finish;
    }

    if (fflush(file) == EOF)
        goto finish;

    int synced;
    do {
        synced = fsync(fileno(file));
    } while (synced == -1 && errno == EINTR);

    if (synced == -1)
        goto finish;

    int closed = fclose(file);
    file = NULL;

    if (closed == EOF)
        goto finish;

    if (rename(temporary, storage_path) == -1)
        goto finish;

    status = 0;

finish:
    {
        int saved_errno = errno;

        if (file != NULL)
            fclose(file);

        if (status == -1)
            unlink(temporary);

        free(temporary);

        if (status == -1)
            errno = saved_errno ? saved_errno : EIO;

        return status;
    }
}

static int hex_digit(unsigned char ch)
{
    if (ch >= '0' && ch <= '9')
        return ch - '0';
    if (ch >= 'A' && ch <= 'F')
        return ch - 'A' + 10;
    if (ch >= 'a' && ch <= 'f')
        return ch - 'a' + 10;
    return -1;
}

static char *decode_path(const char *text, size_t length)
{
    if (length == 0 || length % 2 != 0) {
        errno = EINVAL;
        return NULL;
    }

    char *path = malloc(length / 2 + 1);
    if (path == NULL)
        return NULL;

    for (size_t i = 0; i < length; i += 2) {
        int high = hex_digit((unsigned char)text[i]);
        int low = hex_digit((unsigned char)text[i + 1]);

        if (high < 0 || low < 0 || (high == 0 && low == 0)) {
            free(path);
            errno = EINVAL;
            return NULL;
        }

        path[i / 2] = (char)((high << 4) | low);
    }

    path[length / 2] = '\0';
    return path;
}

static int parse_record(RelationList *list,
                        const char *line, size_t length)
{
    if (length == 0 || line[length - 1] != '\n') {
        errno = EINVAL;
        return -1;
    }

    length--;
    const char *separator = memchr(line, '\t', length);

    if (separator == NULL) {
        errno = EINVAL;
        return -1;
    }

    size_t source_length = (size_t)(separator - line);
    size_t target_length = length - source_length - 1;

    char *source = decode_path(line, source_length);
    if (source == NULL)
        return -1;

    char *target = decode_path(separator + 1, target_length);

    if (target == NULL) {
        int saved_errno = errno;
        free(source);
        errno = saved_errno;
        return -1;
    }

    int status = append_relation(list, source, target);
    int saved_errno = errno;

    free(source);
    free(target);
    errno = saved_errno;

    return status == -1 ? -1 : 0;
}

int relations_load(const char *storage_path, RelationList *list)
{
    if (storage_path == NULL || storage_path[0] == '\0' ||
        list == NULL) {
        errno = EINVAL;
        return -1;
    }

    if (list->items != NULL ||
        list->count != 0 || list->capacity != 0) {
        errno = EINVAL;
        return -1;
    }

    int fd = open(storage_path,
                  O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);

    if (fd == -1)
        return errno == ENOENT ? 0 : -1;

    struct stat info;

    if (fstat(fd, &info) == -1) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return -1;
    }

    if (!S_ISREG(info.st_mode)) {
        close(fd);
        errno = EINVAL;
        return -1;
    }

    FILE *file = fdopen(fd, "rb");

    if (file == NULL) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return -1;
    }

    RelationList loaded;
    relation_list_init(&loaded);

    char *line = NULL;
    size_t capacity = 0;
    int status = -1;

    const char header[] = "FILENAME_GUARD_RELATIONS_V1\n";

    errno = 0;
    ssize_t length = getline(&line, &capacity, file);

    if (length < 0) {
        if (errno == 0)
            errno = feof(file) ? EINVAL : EIO;
        goto finish;
    }

    if ((size_t)length != sizeof(header) - 1 ||
        memcmp(line, header, sizeof(header) - 1) != 0) {
        errno = EINVAL;
        goto finish;
    }

    for (;;) {
        errno = 0;
        length = getline(&line, &capacity, file);

        if (length < 0) {
            if (feof(file))
                break;
            if (errno == 0)
                errno = EIO;
            goto finish;
        }

        if (parse_record(&loaded, line, (size_t)length) == -1)
            goto finish;
    }

    int closed = fclose(file);
    file = NULL;

    if (closed == EOF)
        goto finish;

    *list = loaded;
    relation_list_init(&loaded);
    status = 0;

finish:
    {
        int saved_errno = errno;
        free(line);
        relation_list_free(&loaded);

        if (file != NULL)
            fclose(file);

        if (status == -1)
            errno = saved_errno ? saved_errno : EIO;

        return status;
    }
}

static const char *stored_path_status(const char *path)
{
    struct stat info;

    if (lstat(path, &info) == 0)
        return S_ISREG(info.st_mode) ? "존재" : "일반 파일이 아님";

    if (errno == ENOENT || errno == ENOTDIR)
        return "현재 경로 없음";

    return "접근 확인 실패";
}

static int print_related(FILE *output,
                         const char *label, const char *path)
{
    if (fprintf(output, "%s: ", label) < 0)
        return -1;

    const unsigned char *p = (const unsigned char *)path;

    while (*p != '\0') {
        if (*p == '\\') {
            if (fputs("\\\\", output) == EOF)
                return -1;
        } else if (*p < 32 || *p == 127) {
            if (fprintf(output, "\\x%02X", (unsigned int)*p) < 0)
                return -1;
        } else if (fputc(*p, output) == EOF) {
            return -1;
        }
        p++;
    }

    return fprintf(output, " [%s]\n", stored_path_status(path)) < 0
           ? -1 : 0;
}

int relations_show(const RelationList *list,
                   const char *path, FILE *output)
{
    if (list == NULL || path == NULL || path[0] != '/' ||
        output == NULL || list->count > list->capacity ||
        (list->count > 0 && list->items == NULL)) {
        errno = EINVAL;
        return -1;
    }

    if (print_related(output, "조회 파일", path) == -1)
        return -1;

    size_t matched = 0;

    for (size_t i = 0; i < list->count; i++) {
        const FileRelation *item = &list->items[i];

        if (strcmp(item->target, path) == 0) {
            if (print_related(output, "등록된 원본",
                              item->source) == -1)
                return -1;
            matched++;
        }

        if (strcmp(item->source, path) == 0) {
            if (print_related(output, "등록된 후속 파일",
                              item->target) == -1)
                return -1;
            matched++;
        }
    }

    if (matched == 0 &&
        fputs("등록된 관계가 없습니다.\n", output) == EOF)
        return -1;

    return fflush(output) == EOF ? -1 : 0;
}

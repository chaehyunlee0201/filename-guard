#define _POSIX_C_SOURCE 200809L

#include "compare.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static FILE *open_regular_file(const char *path)
{
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
    if (fd == -1)
        return NULL;

    struct stat info;

    if (fstat(fd, &info) == -1) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return NULL;
    }

    if (!S_ISREG(info.st_mode)) {
        close(fd);
        errno = EINVAL;
        return NULL;
    }

    FILE *file = fdopen(fd, "rb");

    if (file == NULL) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
    }

    return file;
}

static int print_line(FILE *output, const char *label,
                      const char *line, size_t length, int present)
{
    if (fprintf(output, "  %s: ", label) < 0)
        return -1;

    if (!present)
        return fputs("<해당 줄 없음>\n", output) == EOF ? -1 : 0;

    int newline = length > 0 && line[length - 1] == '\n';
    size_t content_length = length - (size_t)newline;

    for (size_t i = 0; i < content_length; i++) {
        unsigned char ch = (unsigned char)line[i];

        if (ch == '\\') {
            if (fputs("\\\\", output) == EOF)
                return -1;
        } else if (ch == '\t') {
            if (fputs("\\t", output) == EOF)
                return -1;
        } else if (ch == '\r') {
            if (fputs("\\r", output) == EOF)
                return -1;
        } else if (ch < 32 || ch == 127) {
            if (fprintf(output, "\\x%02X", (unsigned int)ch) < 0)
                return -1;
        } else if (fputc(ch, output) == EOF) {
            return -1;
        }
    }

    const char *ending = newline ?
        " [줄바꿈 있음]\n" : " [줄바꿈 없음]\n";

    return fputs(ending, output) == EOF ? -1 : 0;
}

int compare_files(const char *left_path,
                  const char *right_path,
                  FILE *output,
                  CompareResult *result)
{
    if (left_path == NULL || right_path == NULL || result == NULL ||
        left_path[0] == '\0' || right_path[0] == '\0') {
        errno = EINVAL;
        return -1;
    }

    FILE *left = NULL;
    FILE *right = NULL;
    char *left_line = NULL;
    char *right_line = NULL;
    size_t left_capacity = 0;
    size_t right_capacity = 0;
    size_t line_number = 0;
    int status = -1;

    CompareResult summary = {.identical = 1};

    left = open_regular_file(left_path);
    if (left == NULL)
        goto finish;

    right = open_regular_file(right_path);
    if (right == NULL)
        goto finish;

    for (;;) {
        errno = 0;
        ssize_t left_length =
            getline(&left_line, &left_capacity, left);

        if (left_length < 0 && !feof(left)) {
            if (errno == 0)
                errno = EIO;
            goto finish;
        }

        errno = 0;
        ssize_t right_length =
            getline(&right_line, &right_capacity, right);

        if (right_length < 0 && !feof(right)) {
            if (errno == 0)
                errno = EIO;
            goto finish;
        }

        if (left_length < 0 && right_length < 0)
            break;

        line_number++;

        if (left_length >= 0)
            summary.left_lines++;
        if (right_length >= 0)
            summary.right_lines++;

        int different = left_length != right_length;

        if (!different && left_length > 0) {
            different = memcmp(left_line, right_line,
                               (size_t)left_length) != 0;
        }

        if (!different)
            continue;

        summary.identical = 0;
        summary.different_lines++;

        if (output == NULL)
            continue;

        if (fprintf(output, "\n%zu번째 줄\n", line_number) < 0)
            goto finish;

        if (print_line(output, "왼쪽", left_line,
                       left_length >= 0 ? (size_t)left_length : 0,
                       left_length >= 0) == -1)
            goto finish;

        if (print_line(output, "오른쪽", right_line,
                       right_length >= 0 ? (size_t)right_length : 0,
                       right_length >= 0) == -1)
            goto finish;
    }

    if (output != NULL && fflush(output) == EOF)
        goto finish;

    if (fclose(left) == EOF) {
        left = NULL;
        goto finish;
    }
    left = NULL;

    if (fclose(right) == EOF) {
        right = NULL;
        goto finish;
    }
    right = NULL;

    *result = summary;
    status = 0;

finish:
    {
        int saved_errno = errno;

        free(left_line);
        free(right_line);

        if (left != NULL)
            fclose(left);
        if (right != NULL)
            fclose(right);

        if (status == -1)
            errno = saved_errno ? saved_errno : EIO;

        return status;
    }
}

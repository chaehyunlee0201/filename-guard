#define _POSIX_C_SOURCE 200809L

#include "file_ops.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

int create_empty_file(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        errno = EINVAL;
        return -1;
    }

    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
                  0666);

    if (fd == -1)
        return -1;

    if (close(fd) == -1) {
        int saved_errno = errno;
        unlink(path);
        errno = saved_errno;
        return -1;
    }

    return 0;
}

static int write_all(int fd, const char *buffer, size_t length)
{
    size_t written = 0;

    while (written < length) {
        ssize_t count = write(fd, buffer + written, length - written);

        if (count == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }

        if (count == 0) {
            errno = EIO;
            return -1;
        }

        written += (size_t)count;
    }

    return 0;
}

int copy_file_exclusive(const char *source, const char *target)
{
    if (source == NULL || target == NULL ||
        source[0] == '\0' || target[0] == '\0') {
        errno = EINVAL;
        return -1;
    }

    int source_fd = open(source,
                         O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (source_fd == -1)
        return -1;

    struct stat info;

    if (fstat(source_fd, &info) == -1) {
        int saved_errno = errno;
        close(source_fd);
        errno = saved_errno;
        return -1;
    }

    if (!S_ISREG(info.st_mode)) {
        close(source_fd);
        errno = EINVAL;
        return -1;
    }

    int target_fd = open(target,
                         O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
                         0666);

    if (target_fd == -1) {
        int saved_errno = errno;
        close(source_fd);
        errno = saved_errno;
        return -1;
    }

    char buffer[8192];

    for (;;) {
        ssize_t count = read(source_fd, buffer, sizeof(buffer));

        if (count == -1) {
            if (errno == EINTR)
                continue;
            goto fail;
        }

        if (count == 0)
            break;

        if (write_all(target_fd, buffer, (size_t)count) == -1)
            goto fail;
    }

    if (close(source_fd) == -1) {
        source_fd = -1;
        goto fail;
    }
    source_fd = -1;

    if (close(target_fd) == -1) {
        target_fd = -1;
        goto fail;
    }

    return 0;

fail:
    {
        int saved_errno = errno;

        if (source_fd != -1)
            close(source_fd);
        if (target_fd != -1)
            close(target_fd);

        unlink(target);
        errno = saved_errno;
        return -1;
    }
}

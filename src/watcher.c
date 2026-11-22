//하위 폴더 감시 및 새 파일 생성 시 유사 파일 검색 기능 제공
#define _XOPEN_SOURCE 700

#include "watcher.h"
#include "scan.h"
#include "search.h"
#include <poll.h>
#include <time.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdint.h>
#define EVENT_BUF_SIZE 65536
#define MOVE_TIMEOUT_MS 500

typedef struct {
    uint32_t cookie;
    char *old_path;
    struct timespec timestamp;
} PendingMove;

typedef struct {
    PendingMove *items;
    size_t count;
    size_t capacity;
} PendingMoveList;

#define WATCH_MASK (IN_CREATE | IN_DELETE | IN_MODIFY | \
                    IN_MOVED_FROM | IN_MOVED_TO | \
                    IN_DELETE_SELF | IN_MOVE_SELF)

/* 감시 중인 디렉터리 하나 */
typedef struct {
    int wd;
    char *path;
} WatchEntry;

/* 감시 중인 모든 디렉터리 목록 */
typedef struct {
    WatchEntry *items;
    size_t count;
    size_t capacity;
} WatchList;

/* 두 경로를 안전하게 연결 */
static char *join_path(const char *dir, const char *name)
{
    size_t a = strlen(dir);
    size_t b = strlen(name);

    if (a > SIZE_MAX - b - 2) {
        errno = ENAMETOOLONG;
        return NULL;
    }

    char *result = malloc(a + b + 2);
    if (result == NULL)
        return NULL;

    snprintf(result, a + b + 2, "%s/%s", dir, name);
    return result;
}

/* 감시 번호로 디렉터리 경로 찾기 */
static const char *find_watch_path(const WatchList *list, int wd)
{
    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].wd == wd)
            return list->items[i].path;
    }

    return NULL;
}

/* 감시 목록에서 기존 항목 제거 */
static void remove_watch_entry(WatchList *list, int wd)
{
    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].wd == wd) {
            free(list->items[i].path);

            list->items[i] = list->items[list->count - 1];
            list->count--;
            return;
        }
    }
}

/* 감시 목록 메모리 해제 */
static void free_watch_list(WatchList *list)
{
    for (size_t i = 0; i < list->count; i++)
        free(list->items[i].path);

    free(list->items);

    *list = (WatchList){0};
}

static int is_same_or_child_path(const char *path,
                                 const char *parent)
{
    size_t len = strlen(parent);

    return strcmp(path, parent) == 0 ||
           (strncmp(path, parent, len) == 0 &&
            path[len] == '/');
}

static void remove_watch_subtree(int fd,
                                 WatchList *list,
                                 const char *path)
{
    for (size_t i = 0; i < list->count;) {
        if (is_same_or_child_path(list->items[i].path, path)) {
            int wd = list->items[i].wd;

            printf("[폴더 감시 해제] %s\n",
                   list->items[i].path);

            inotify_rm_watch(fd, wd);
            remove_watch_entry(list, wd);
        } else {
            i++;
        }
    }
}
//폴더 이동 이벤트가 발생한 뒤 몇 밀리초가 지났는지 계산
static long elapsed_ms(const struct timespec *start)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1)
        return -1;

    return (now.tv_sec - start->tv_sec) * 1000L +
           (now.tv_nsec - start->tv_nsec) / 1000000L;
}

static int add_pending_move(PendingMoveList *list,
                            uint32_t cookie,
                            const char *path)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1)
        return -1;

    if (list->count == list->capacity) {
        size_t new_capacity =
            list->capacity == 0 ? 8 : list->capacity * 2;

        if (new_capacity < list->capacity ||
            new_capacity > SIZE_MAX / sizeof(PendingMove)) {
            errno = ENOMEM;
            return -1;
        }

        PendingMove *new_items =
            realloc(list->items,
                    new_capacity * sizeof(PendingMove));

        if (new_items == NULL)
            return -1;

        list->items = new_items;
        list->capacity = new_capacity;
    }

    char *copy = strdup(path);

    if (copy == NULL)
        return -1;

    list->items[list->count] = (PendingMove){
        .cookie = cookie,
        .old_path = copy,
        .timestamp = now
    };

    list->count++;
    return 0;
}

static void remove_pending_move(PendingMoveList *list,
                                size_t index)
{
    free(list->items[index].old_path);

    for (size_t i = index + 1; i < list->count; i++)
        list->items[i - 1] = list->items[i];

    list->count--;
}

static int find_pending_move(const PendingMoveList *list,
                             uint32_t cookie)
{
    if (cookie == 0)
        return -1;

    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].cookie == cookie)
            return (int)i;
    }

    return -1;
}
static void free_pending_moves(PendingMoveList *list)
{
    for (size_t i = 0; i < list->count; i++)
        free(list->items[i].old_path);

    free(list->items);
    *list = (PendingMoveList){0};
}
static void expire_pending_moves(int fd,
                                 WatchList *watches,
                                 PendingMoveList *pending)
{
    for (size_t i = 0; i < pending->count;) {
        long age = elapsed_ms(&pending->items[i].timestamp);

        if (age >= MOVE_TIMEOUT_MS) {
            printf("[외부 이동 감지] %s\n",
                   pending->items[i].old_path);

            remove_watch_subtree(
                fd, watches, pending->items[i].old_path);

            remove_pending_move(pending, i);
        } else {
            i++;
        }
    }
}
/* 디렉터리 하나를 감시 대상으로 등록 */
static int add_single_watch(int fd, WatchList *list, const char *path)
{
    int wd = inotify_add_watch(fd, path, WATCH_MASK | IN_ONLYDIR);

    if (wd == -1)
        return -1;

    /* 이미 등록된 감시 번호인지 확인 */
    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].wd == wd) {
            char *copy = strdup(path);

            if (copy == NULL)
                return -1;

            free(list->items[i].path);
            list->items[i].path = copy;
            return 0;
        }
    }

    if (list->count == list->capacity) {
        size_t new_capacity =
            list->capacity == 0 ? 16 : list->capacity * 2;

        if (new_capacity < list->capacity ||
            new_capacity > SIZE_MAX / sizeof(WatchEntry)) {
            errno = ENOMEM;
            return -1;
        }

        WatchEntry *new_items =
            realloc(list->items, new_capacity * sizeof(WatchEntry));

        if (new_items == NULL)
            return -1;

        list->items = new_items;
        list->capacity = new_capacity;
    }

    char *copy = strdup(path);

    if (copy == NULL)
        return -1;

    list->items[list->count].wd = wd;
    list->items[list->count].path = copy;
    list->count++;

    printf("[폴더 감시 등록] %s\n", path);
    return 0;
}

/* 폴더와 모든 하위 폴더를 재귀적으로 등록 */
static int add_watch_recursive(int fd, WatchList *list, const char *path)
{
    struct stat st;

    /* 심볼릭 링크는 따라가지 않음 */
    if (lstat(path, &st) == -1)
        return -1;

    if (!S_ISDIR(st.st_mode))
        return 0;

    if (add_single_watch(fd, list, path) == -1)
        return -1;

    DIR *dir = opendir(path);

    if (dir == NULL)
        return -1;

    struct dirent *entry;

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0 ||
            strcmp(entry->d_name, ".git") == 0)
            continue;

        char *child = join_path(path, entry->d_name);

        if (child == NULL) {
            closedir(dir);
            return -1;
        }

        if (lstat(child, &st) == 0 && S_ISDIR(st.st_mode)) {
            if (add_watch_recursive(fd, list, child) == -1) {
                fprintf(stderr,
                        "[경고] 하위 폴더 감시 실패: %s\n", child);
            }
        }

        free(child);
    }

    closedir(dir);
    return 0;
}

/* 새 파일과 이름이 비슷한 기존 파일 검색 */
static void check_similar_files(const char *root,
                                const char *new_path,
                                const char *new_name)
{
    FileList files;
    file_list_init(&files);

    if (scan_directory(root, &files) == -1) {
        perror("scan_directory");
        file_list_free(&files);
        return;
    }

    CandidateList candidates = {0};

    if (find_candidates(&files, new_name, &candidates) == -1) {
        perror("find_candidates");
        file_list_free(&files);
        return;
    }

    for (size_t i = 0; i < candidates.count; i++) {
        Candidate candidate = candidates.items[i];
        FileEntry *entry = &files.items[candidate.file_index];

        /* 새 파일 자기 자신만 제외 */
        if (strcmp(entry->path, new_path) == 0)
            continue;

        printf("[유사 파일 경고]\n");
        printf("새 파일: %s\n", new_path);
        printf("기존 파일: %s\n", entry->path);
        printf("유사 유형: %s\n",
               similarity_label(candidate.type));
    }

    candidate_list_free(&candidates);
    file_list_free(&files);
}

/* 실시간 감시 시작 */
int watch_directory(const char *path)
{
    char *root = realpath(path, NULL);

    if (root == NULL) {
        perror("realpath");
        return -1;
    }

    int fd = inotify_init1(IN_CLOEXEC);

    if (fd == -1) {
        perror("inotify_init1");
        free(root);
        return -1;
    }

    WatchList watches = {0};

    if (add_watch_recursive(fd, &watches, root) == -1) {
        perror("add_watch_recursive");
        free_watch_list(&watches);
        close(fd);
        free(root);
        return -1;
    }

    printf("\n감시 시작: %s\n", root);
    printf("등록된 폴더: %zu개\n", watches.count);
   printf("감시를 종료하고 메뉴로 돌아가려면 q를 입력하고 Enter를 누르세요.\n\n");
    fflush(stdout);

    char buffer[EVENT_BUF_SIZE]
        __attribute__((aligned(__alignof__(struct inotify_event))));

int result = 0;
PendingMoveList pending = {0};

while (1) {
    struct pollfd pfds[2] = {
        {
            .fd = fd,
            .events = POLLIN
        },
        {
            .fd = STDIN_FILENO,
            .events = POLLIN
        }
    };

    int timeout = -1;

    if (pending.count > 0) {
        timeout = MOVE_TIMEOUT_MS;

        for (size_t i = 0; i < pending.count; i++) {
            long age = elapsed_ms(&pending.items[i].timestamp);

            if (age >= 0 && age < timeout)
                timeout = (int)(MOVE_TIMEOUT_MS - age);
            else if (age >= MOVE_TIMEOUT_MS)
                timeout = 0;
        }
    }

    int ready = poll(pfds, 2, timeout);

    if (ready == -1) {
        if (errno == EINTR)
            continue;

        perror("poll");
        result = -1;
        break;
    }

    if (ready == 0) {
    expire_pending_moves(fd, &watches, &pending);
    continue;
}

if (pfds[1].revents & POLLIN) {
    char input[128];

    if (fgets(input, sizeof(input), stdin) == NULL) {
        printf("\n입력이 종료되어 감시를 중단합니다.\n");
        break;
    }

    if (input[0] == 'q' &&
        (input[1] == '\n' || input[1] == '\0')) {
        printf("\n감시를 종료하고 메뉴로 돌아갑니다.\n");
        break;
    }

    printf("종료하려면 q를 입력하고 Enter를 누르세요.\n");
    fflush(stdout);
}

if (pfds[1].revents & (POLLERR | POLLHUP | POLLNVAL)) {
    fprintf(stderr, "표준 입력을 사용할 수 없습니다.\n");
    result = -1;
    break;
}

if (!(pfds[0].revents & POLLIN)) {
    expire_pending_moves(fd, &watches, &pending);
    continue;
}

    ssize_t length = read(fd, buffer, sizeof(buffer));

        if (length == -1) {
            if (errno == EINTR)
                continue;

            perror("read");
            result = -1;
            break;
        }

        for (char *ptr = buffer;
             ptr < buffer + length;) {

            struct inotify_event *event =
                (struct inotify_event *)ptr;

            ptr += sizeof(struct inotify_event) + event->len;

            if (event->mask & IN_Q_OVERFLOW) {
                fprintf(stderr,
                        "[경고] 이벤트 누락 발생: 재검사가 필요합니다.\n");
                continue;
            }

            if (event->mask & IN_IGNORED) {
                remove_watch_entry(&watches, event->wd);
                continue;
            }

            const char *dir_path =
                find_watch_path(&watches, event->wd);

            if (dir_path == NULL)
                continue;

            if (event->len == 0)
                continue;

            char *full_path = join_path(dir_path, event->name);

            if (full_path == NULL) {
                perror("join_path");
                continue;
            }

            if (event->mask & IN_CREATE) {
                printf("[생성] %s\n", full_path);

                if (event->mask & IN_ISDIR) {
                    if (strcmp(event->name, ".git") != 0) {
                        if (add_watch_recursive(fd, &watches,
                                                full_path) == -1)
                            perror("add_watch_recursive");
                    }
                } else {
                    check_similar_files(root, full_path, event->name);
                }
            }

            if (event->mask & IN_MOVED_TO) {
                printf("[이동/이름 변경 후] %s\n", full_path);
                if (event->mask & IN_ISDIR) {
                    int index = find_pending_move(&pending, event->cookie);

                    if (index >= 0)
                        remove_pending_move(&pending, (size_t)index);
                }

                if (event->mask & IN_ISDIR) {
                    if (strcmp(event->name, ".git") != 0) {
                        if (add_watch_recursive(fd, &watches,
                                                full_path) == -1)
                            perror("add_watch_recursive");
                    }
                } else {
                    check_similar_files(root, full_path, event->name);
                }
            }

            if (event->mask & IN_DELETE)
                printf("[삭제] %s\n", full_path);

            if (event->mask & IN_MODIFY)
                printf("[수정] %s\n", full_path);

            if (event->mask & IN_MOVED_FROM) {
            printf("[이동/이름 변경 전] %s\n", full_path);

            if (event->mask & IN_ISDIR) {
                if (add_pending_move(&pending,
                                    event->cookie,
                                    full_path) == -1) {
                    perror("add_pending_move");
                }
            }
        }
            fflush(stdout);
            free(full_path);
        }

        expire_pending_moves(fd, &watches, &pending);
    }
    free_pending_moves(&pending);
    free_watch_list(&watches);
    close(fd);
    free(root);

    return result;
}

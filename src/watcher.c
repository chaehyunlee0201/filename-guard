//지정한 디렉터리 한 단계만 감시
//하위 디렉터리까지 자동으로 감시 X
#include "watcher.h"
#include "scan.h"
#include "search.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/inotify.h>
#include <errno.h>

#define EVENT_BUF_SIZE 4096

// 유사 파일 검사
// 유사 파일 검사
static void check_similar_files(const char *root, const char *new_name)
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

    // 새로 생성된 파일의 전체 경로 만들기
    size_t path_length = strlen(root) + strlen(new_name) + 2;
    char *new_path = malloc(path_length);

    if (new_path == NULL) {
        perror("malloc");
        candidate_list_free(&candidates);
        file_list_free(&files);
        return;
    }

    snprintf(new_path, path_length, "%s/%s", root, new_name);

    for (size_t i = 0; i < candidates.count; i++) {
        Candidate candidate = candidates.items[i];
        FileEntry *entry = &files.items[candidate.file_index];

        // 전체 경로가 같을 때만 자기 자신으로 판단
        if (strcmp(entry->path, new_path) == 0)
            continue;

        printf("[유사 파일 경고]\n");
        printf("새 파일: %s\n", new_path);
        printf("기존 파일: %s\n", entry->path);
        printf("유사 유형: %s\n",
               similarity_label(candidate.type));
    }

    free(new_path);
    candidate_list_free(&candidates);
    file_list_free(&files);
}
//실시간 파일 감시
int watch_directory(const char *path)
{
    int fd = inotify_init1(IN_CLOEXEC);

    if (fd == -1) {
        perror("inotify_init1");
        return -1;
    }

    int wd = inotify_add_watch(
        fd,
        path,
        IN_CREATE | IN_DELETE | IN_MODIFY | IN_MOVED_FROM | IN_MOVED_TO
    );

    if (wd == -1) {
        perror("inotify_add_watch");
        close(fd);
        return -1;
    }

    printf("감시 시작: %s\n", path);
    printf("종료하려면 Ctrl+C를 누르세요.\n");
    fflush(stdout);

    char buffer[EVENT_BUF_SIZE]
        __attribute__((aligned(__alignof__(struct inotify_event))));

    while (1) {
        ssize_t length = read(fd, buffer, sizeof(buffer));

        if (length == -1) {
            if (errno == EINTR)
                continue;

            perror("read");
            break;
        }

        for (char *ptr = buffer;
             ptr < buffer + length;) {

            struct inotify_event *event =
                (struct inotify_event *)ptr;

            if (event->len > 0) {
                if (event->mask & IN_CREATE) {
                    printf("[생성] %s\n", event->name);

                    if (!(event->mask & IN_ISDIR)) {
                        check_similar_files(path, event->name);
                        }
                    }

                if (event->mask & IN_DELETE)
                    printf("[삭제] %s\n", event->name);

                if (event->mask & IN_MODIFY)
                    printf("[수정] %s\n", event->name);

                if (event->mask & IN_MOVED_FROM)
                    printf("[이름 변경/이동 전] %s\n", event->name);

                if (event->mask & IN_MOVED_TO)
                    printf("[이름 변경/이동 후] %s\n", event->name);

                fflush(stdout);
            }

            ptr += sizeof(struct inotify_event) + event->len;
        }
    }

    inotify_rm_watch(fd, wd);
    close(fd);

    return -1;
}

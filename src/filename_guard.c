#define _XOPEN_SOURCE 700

#include "precheck_ui.h"
#include "watcher.h"
#include "confusion_map.h"
#include "file_quiz.h"
#include "search.h"
#include "compare.h"
#include "file_ops.h"
#include "relations.h"
#include "visualization.h"

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int ask_record(void)
{
    for (;;) {
        char *line = NULL;
        size_t capacity = 0;

        fputs("원본과 수정본 관계를 저장할까요? (1: 예, 0: 아니요): ",
              stdout);
        fflush(stdout);

        errno = 0;
        ssize_t length = getline(&line, &capacity, stdin);

        if (length < 0) {
            int saved_errno = errno;
            int ended = feof(stdin);
            free(line);

            if (ended)
                return 0;

            errno = saved_errno ? saved_errno : EIO;
            return -1;
        }

        if (length > 64 ||
            memchr(line, '\0', (size_t)length) != NULL) {
            free(line);
            puts("0 또는 1을 입력하세요.");
            continue;
        }

        char *start = line;
        while (isspace((unsigned char)*start))
            start++;

        char *end = start + strlen(start);
        while (end > start && isspace((unsigned char)end[-1]))
            *--end = '\0';

        int answer = strcmp(start, "1") == 0 ? 1 :
                     strcmp(start, "0") == 0 ? 0 : -1;
        free(line);

        if (answer >= 0)
            return answer;

        puts("0 또는 1을 입력하세요.");
    }
}

static char *relation_storage(const char *root)
{
    const char suffix[] = "/.filename_guard/relations.db";
    size_t length = strlen(root);

    if (length > SIZE_MAX - sizeof(suffix)) {
        errno = ENAMETOOLONG;
        return NULL;
    }

    char *path = malloc(length + sizeof(suffix));
    if (path == NULL)
        return NULL;

    memcpy(path, root, length);
    memcpy(path + length, suffix, sizeof(suffix));

    char *separator = strrchr(path, '/');
    *separator = '\0';

    if (mkdir(path, 0700) == -1 && errno != EEXIST)
        goto fail;

    struct stat info;

    if (lstat(path, &info) == -1)
        goto fail;

    if (!S_ISDIR(info.st_mode)) {
        errno = ENOTDIR;
        goto fail;
    }

    *separator = '/';
    return path;

fail:
    {
        int saved_errno = errno;
        free(path);
        errno = saved_errno;
        return NULL;
    }
}

static int record_copy(const char *root,
                       const PrecheckRequest *request)
{
    char *path = relation_storage(root);
    if (path == NULL)
        return -1;

    RelationList list;
    relation_list_init(&list);
    int status = -1;

    if (relations_load(path, &list) == -1)
        goto finish;

    int added = relation_add(&list, request->source_path,
                             request->target_path);
    if (added == -1)
        goto finish;

    if (added == 0 && relations_save(path, &list) == -1)
        goto finish;

    status = 0;

finish:
    {
        int saved_errno = errno;
        relation_list_free(&list);
        free(path);
        errno = saved_errno;
        return status;
    }
}

static int creation_main(int argc, char *argv[])
{
    if (argc != 4) {
        fprintf(stderr,
                "사용법: %s <프로젝트 폴더> <생성 폴더> <파일 이름>\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    char *root = realpath(argv[1], NULL);

    if (root == NULL) {
        perror("프로젝트 경로 확인 실패");
        return EXIT_FAILURE;
    }

    PrecheckRequest request;
    precheck_request_init(&request);
    int exit_status = EXIT_FAILURE;

    int selected =
        run_precheck_menu(root, argv[2], argv[3], &request);

    if (selected == -1) {
        perror("생성 전 검사 실패");
        goto finish;
    }

    if (selected == 0) {
        puts("취소했습니다. 파일은 생성되지 않았습니다.");
        exit_status = EXIT_SUCCESS;
        goto finish;
    }

    int copied = request.mode == PRECHECK_COPY;

    int created = copied ?
        copy_file_exclusive(request.source_path, request.target_path) :
        create_empty_file(request.target_path);

    if (created == -1) {
        perror("파일 생성 실패");
        goto finish;
    }

    printf("\n%s: %s\n",
           copied ? "복사본 생성 완료" : "빈 파일 생성 완료",
           request.target_path);

    exit_status = EXIT_SUCCESS;

    if (copied) {
        int answer = ask_record();

        if (answer == -1) {
            perror("관계 등록 입력 오류");
            puts("파일은 생성됐지만 관계는 등록하지 못했습니다.");
            exit_status = 2;
        } else if (answer == 0) {
            puts("관계는 등록하지 않았습니다.");
        } else if (record_copy(root, &request) == -1) {
            perror("관계 기록 실패");
            puts("파일은 생성됐지만 관계는 저장하지 못했습니다.");
            exit_status = 2;
        } else {
            puts("원본과 수정본 관계를 저장했습니다.");
        }
    }

finish:
    precheck_request_free(&request);
    free(root);
    return exit_status;
}


/* 반환값: 입력 성공 1, 입력 종료 0, 오류 -1 */
static int menu_input(const char *prompt, char **value)
{
    *value = NULL;

    for (;;) {
        char *line = NULL;
        size_t capacity = 0;

        fputs(prompt, stdout);
        fflush(stdout);

        errno = 0;
        ssize_t length = getline(&line, &capacity, stdin);

        if (length < 0) {
            int saved_errno = errno;
            int ended = feof(stdin);
            free(line);

            if (ended)
                return 0;

            errno = saved_errno ? saved_errno : EIO;
            return -1;
        }

        if (memchr(line, '\0', (size_t)length) != NULL) {
            free(line);
            puts("잘못된 입력입니다. 다시 입력하세요.");
            continue;
        }

        if (length > 0 && line[length - 1] == '\n')
            line[--length] = '\0';
        if (length > 0 && line[length - 1] == '\r')
            line[--length] = '\0';

        if (length == 0) {
            free(line);
            puts("값을 입력하세요.");
            continue;
        }

        *value = line;
        return 1;
    }
}

static int menu_create(char *program)
{
    char *root = NULL;
    char *directory = NULL;
    char *name = NULL;
    int status;

    status = menu_input("프로젝트 폴더: ", &root);
    if (status != 1)
        goto finish;

    status = menu_input("생성할 기존 폴더: ", &directory);
    if (status != 1)
        goto finish;

    status = menu_input("새 파일 이름: ", &name);
    if (status != 1)
        goto finish;

    char *arguments[] = {program, root, directory, name, NULL};
    int result = creation_main(4, arguments);

    if (result != EXIT_SUCCESS)
        puts("작업 결과를 확인하세요. 메인 메뉴로 돌아갑니다.");

    status = 1;

finish:
    {
        int saved_errno = errno;
        free(root);
        free(directory);
        free(name);
        errno = saved_errno;
        return status;
    }
}


static void search_action(const char *root, const char *name)
{
    FileList files;
    CandidateList candidates = {0};
    file_list_init(&files);

    if (scan_directory(root, &files) == -1) {
        perror("폴더 탐색 실패");
        goto finish;
    }

    if (find_candidates(&files, name, &candidates) == -1) {
        perror("후보 검색 실패");
        goto finish;
    }

    printf("\n검색 이름: %s\n검색 대상: %zu개\n\n",
           name, files.count);

    for (size_t i = 0; i < candidates.count; i++) {
        const Candidate *candidate = &candidates.items[i];
        const FileEntry *file = &files.items[candidate->file_index];

        printf("%zu. [%s] %s\n", i + 1,
               similarity_label(candidate->type), file->path);
    }

    if (candidates.count == 0)
        puts("유사한 이름의 파일이 없습니다.");

    printf("\n유사 후보: %zu개\n", candidates.count);

    if (files.skipped_dirs || files.skipped_entries) {
        fprintf(stderr,
                "일부 항목을 확인하지 못했습니다."
                " 폴더 %zu개, 항목 %zu개\n",
                files.skipped_dirs, files.skipped_entries);
    }

finish:
    candidate_list_free(&candidates);
    file_list_free(&files);
}

static void compare_action(const char *left, const char *right)
{
    CompareResult result;

    if (compare_files(left, right, stdout, &result) == -1) {
        perror("내용 비교 실패");
        return;
    }

    printf("\n비교 결과: %s\n",
           result.identical ? "동일한 내용" : "다른 내용");
    printf("왼쪽 파일: %zu줄\n", result.left_lines);
    printf("오른쪽 파일: %zu줄\n", result.right_lines);
    printf("차이가 있는 줄: %zu개\n", result.different_lines);
}

static void relations_action(const char *project, const char *file)
{
    char *root = realpath(project, NULL);
    char *storage = NULL;
    char *query = NULL;
    RelationList list;
    relation_list_init(&list);

    if (root == NULL) {
        perror("프로젝트 경로 확인 실패");
        goto finish;
    }

    struct stat info;
    if (stat(root, &info) == -1) {
        perror("프로젝트 정보 확인 실패");
        goto finish;
    }

    if (!S_ISDIR(info.st_mode)) {
        fputs("프로젝트 경로는 폴더여야 합니다.\n", stderr);
        goto finish;
    }

    const char suffix[] = "/.filename_guard/relations.db";
    size_t length = strlen(root);

    if (length > SIZE_MAX - sizeof(suffix)) {
        fputs("프로젝트 경로가 너무 깁니다.\n", stderr);
        goto finish;
    }

    storage = malloc(length + sizeof(suffix));
    if (storage == NULL) {
        perror("기록 경로 할당 실패");
        goto finish;
    }

    memcpy(storage, root, length);
    memcpy(storage + length, suffix, sizeof(suffix));

    if (relations_load(storage, &list) == -1) {
        perror("관계 불러오기 실패");
        goto finish;
    }

    if (list.count == 0) {
        puts("저장된 파일 관계가 없습니다.");
        goto finish;
    }

    query = realpath(file, NULL);

    if (query == NULL &&
        (errno == ENOENT || errno == ENOTDIR) &&
        file[0] == '/') {
        query = strdup(file);
    }

    if (query == NULL) {
        perror("조회 경로 확인 실패");
        puts("삭제된 파일은 기록 당시의 절대 경로를 입력하세요.");
        goto finish;
    }

    if (relations_show(&list, query, stdout) == -1)
        perror("관계 조회 실패");

finish:
    relation_list_free(&list);
    free(query);
    free(storage);
    free(root);
}

/* 두 값을 입력받고 해당 기능을 실행한다. */
static int menu_pair(const char *first_prompt,
                     const char *second_prompt,
                     void (*action)(const char *, const char *))
{
    char *first = NULL;
    char *second = NULL;

    int status = menu_input(first_prompt, &first);

    if (status == 1)
        status = menu_input(second_prompt, &second);

    if (status == 1)
        action(first, second);

    int saved_errno = errno;
    free(first);
    free(second);
    errno = saved_errno;
    return status;
}

/* 프로젝트 폴더 구조와 저장된 파일 관계를 출력 */
static void visualization_action(const char *project)
{
    char *root = realpath(project, NULL);

    if (root == NULL) {
        perror("프로젝트 경로 확인 실패");
        return;
    }

    struct stat info;
    if (stat(root, &info) == -1 || !S_ISDIR(info.st_mode)) {
        fputs("프로젝트 경로는 기존 폴더여야 합니다.\n", stderr);
        free(root);
        return;
    }

    puts("\n=== 프로젝트 폴더 구조 ===");

    if (visualization_print_tree(root, stdout) == -1)
        perror("폴더 트리 출력 실패");

    /* 기존 관계 조회 기능과 동일한 저장 경로 사용 */
    const char suffix[] = "/.filename_guard/relations.db";
    size_t length = strlen(root);

    if (length > SIZE_MAX - sizeof(suffix)) {
        fputs("프로젝트 경로가 너무 깁니다.\n", stderr);
        free(root);
        return;
    }

    char *storage = malloc(length + sizeof(suffix));

    if (storage == NULL) {
        perror("관계 저장 경로 할당 실패");
        free(root);
        return;
    }

    memcpy(storage, root, length);
    memcpy(storage + length, suffix, sizeof(suffix));

    RelationList list;
    relation_list_init(&list);

    if (relations_load(storage, &list) == -1) {
        perror("관계 불러오기 실패");
    } else if (visualization_print_relations(&list, stdout) == -1) {
        perror("관계도 출력 실패");
    }

    relation_list_free(&list);
    free(storage);
    free(root);
}

static int main_menu(char *program)
{
    for (;;) {
        puts("\n=== Filename Guard ===");
        puts("1. 유사 파일 검색");
        puts("2. 생성 전 검사 / 파일 생성·복사");
        puts("3. 파일 내용 비교");
        puts("4. 파일 관계 조회");
        puts("5. 실시간 폴더 감시");
        puts("6. 파일 혼동 지도");
        puts("7. 파일 스무고개");
        puts("8. 파일 구조 및 관계도 시각화");
        puts("0. 프로그램 종료");

        char *choice = NULL;
        int status = menu_input("선택: ", &choice);

        if (status == -1) {
            perror("메뉴 입력 실패");
            return EXIT_FAILURE;
        }

        if (status == 0) {
            puts("\n프로그램을 종료합니다.");
            return EXIT_SUCCESS;
        }

        if (strcmp(choice, "0") == 0) {
            free(choice);
            puts("프로그램을 종료합니다.");
            return EXIT_SUCCESS;
        }

        if (strcmp(choice, "1") == 0) {
            status = menu_pair("검색할 프로젝트 폴더: ",
                               "검색할 파일 이름: ",
                               search_action);
        } else if (strcmp(choice, "2") == 0) {
            status = menu_create(program);
        } else if (strcmp(choice, "3") == 0) {
            status = menu_pair("왼쪽 파일 경로: ",
                               "오른쪽 파일 경로: ",
                               compare_action);
        } else if (strcmp(choice, "4") == 0) {
            status = menu_pair("관계가 저장된 프로젝트 폴더: ",
                               "조회할 파일 경로: ",
                               relations_action);
        } else if (strcmp(choice, "7") == 0) {
            char *root = NULL;
            status = menu_input("파일을 찾을 프로젝트 폴더: ", &root);

            if (status == 1) {
                if (run_file_quiz(root) == -1)
                    perror("파일 스무고개 실패");
            }

            free(root);
        } else if (strcmp(choice, "6") == 0) {
            char *root = NULL;
            status = menu_input("분석할 프로젝트 폴더: ", &root);

            if (status == 1) {
                if (run_confusion_map_menu(root, stdout) == -1)
                    perror("혼동 지도 분석 실패 또는 미완료");
            }

            free(root);
        } else if (strcmp(choice, "5") == 0) {
            char *path = NULL;
            status = menu_input("감시할 폴더: ", &path);

            if (status == 1) {
                int result = watch_directory(path);

                if (result != 0)
                    fprintf(stderr,
                            "감시가 오류로 종료됐습니다. 반환값: %d\n",
                            result);
            }
            free(path);
        } else if (strcmp(choice, "8") == 0) {
            char *path = NULL;
            status = menu_input("시각화할 프로젝트 폴더: ", &path);

            if (status == 1)
                visualization_action(path);

            free(path);
        } else {
            puts("메뉴에 표시된 번호를 입력하세요.");

            status = 1;
        }

        free(choice);

        if (status == -1) {
            perror("입력 실패");
            return EXIT_FAILURE;
        }

        if (status == 0 || feof(stdin)) {
            puts("\n프로그램을 종료합니다.");
            return EXIT_SUCCESS;
        }
    }
}

int main(int argc, char *argv[])
{
    /* 메뉴와 poll 기반 감시가 같은 표준 입력을 사용한다. */
    if (setvbuf(stdin, NULL, _IONBF, 0) != 0) {
        fputs("표준 입력 설정 실패\n", stderr);
        return EXIT_FAILURE;
    }

    if (argc == 1)
        return main_menu(argv[0]);

    return creation_main(argc, argv);
}

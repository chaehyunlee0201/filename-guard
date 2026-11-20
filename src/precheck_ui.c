#define _POSIX_C_SOURCE 200809L

#include "precheck_ui.h"
#include "precheck.h"
#include "compare.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void precheck_request_init(PrecheckRequest *request)
{
    *request = (PrecheckRequest){0};
}

void precheck_request_free(PrecheckRequest *request)
{
    free(request->target_path);
    free(request->source_path);
    precheck_request_init(request);
}

/* 성공 1, 입력 종료 0, 오류 -1, 잘못된 입력 2 */
static int read_line(const char *prompt, char **text)
{
    char *line = NULL;
    size_t capacity = 0;

    *text = NULL;
    fputs(prompt, stdout);
    fflush(stdout);

    ssize_t length = getline(&line, &capacity, stdin);

    if (length < 0) {
        int saved_errno = errno;
        int input_error = ferror(stdin);
        free(line);

        if (input_error) {
            errno = saved_errno ? saved_errno : EIO;
            return -1;
        }
        return 0;
    }

    if (length > 4096 ||
        memchr(line, '\0', (size_t)length) != NULL) {
        free(line);
        puts("입력이 너무 길거나 올바르지 않습니다.");
        return 2;
    }

    while (length > 0 &&
           (line[length - 1] == '\n' || line[length - 1] == '\r'))
        line[--length] = '\0';

    *text = line;
    return 1;
}

static int read_number(const char *prompt, size_t min,
                       size_t max, size_t *number)
{
    for (;;) {
        char *line = NULL;
        int status = read_line(prompt, &line);

        if (status == 2)
            continue;
        if (status <= 0)
            return status;

        char *start = line;
        while (isspace((unsigned char)*start))
            start++;

        if (!isdigit((unsigned char)*start)) {
            free(line);
            puts("메뉴에 표시된 번호를 입력하세요.");
            continue;
        }

        errno = 0;
        char *end;
        uintmax_t value = strtoumax(start, &end, 10);

        while (isspace((unsigned char)*end))
            end++;

        int valid = errno != ERANGE && *end == '\0' &&
                    value >= min && value <= max;

        free(line);

        if (!valid) {
            puts("메뉴에 표시된 번호를 입력하세요.");
            continue;
        }

        *number = (size_t)value;
        return 1;
    }
}

static void show_precheck(const PrecheckInfo *info)
{
    printf("\n생성 예정 경로: %s\n", info->target_path);

    for (size_t i = 0; i < info->candidates.count; i++) {
        const Candidate *candidate = &info->candidates.items[i];
        const FileEntry *file =
            &info->files.items[candidate->file_index];

        printf("%zu. [%s] %s\n",
               i + 1, similarity_label(candidate->type), file->path);
    }

    if (info->candidates.count == 0)
        puts("유사 후보가 없습니다.");

    if (info->target_exists)
        puts("해당 경로에 기존 항목이 있어 생성할 수 없습니다.");

    if (info->files.skipped_dirs || info->files.skipped_entries) {
        printf("검사 불완전: 폴더 %zu개, 항목 %zu개를 확인하지 못했습니다.\n",
               info->files.skipped_dirs, info->files.skipped_entries);
    }
}

static int save_request(const PrecheckInfo *info,
                        const char *source,
                        PrecheckRequest *request)
{
    char *target_path = strdup(info->target_path);
    if (target_path == NULL)
        return -1;

    char *source_path = NULL;

    if (source != NULL) {
        source_path = strdup(source);

        if (source_path == NULL) {
            int saved_errno = errno;
            free(target_path);
            errno = saved_errno;
            return -1;
        }
    }

    *request = (PrecheckRequest){
        .mode = source != NULL ? PRECHECK_COPY : PRECHECK_EMPTY,
        .target_path = target_path,
        .source_path = source_path
    };

    return 0;
}


static int compare_candidate_files(const PrecheckInfo *info)
{
    if (info->candidates.count < 2) {
        puts("비교하려면 후보가 두 개 이상 있어야 합니다.");
        return 1;
    }

    size_t left, right;
    int status = read_number("왼쪽 후보 번호 (0: 돌아가기): ",
                             0, info->candidates.count, &left);
    if (status <= 0)
        return status;
    if (left == 0)
        return 1;

    status = read_number("오른쪽 후보 번호 (0: 돌아가기): ",
                         0, info->candidates.count, &right);
    if (status <= 0)
        return status;
    if (right == 0)
        return 1;

    if (left == right) {
        puts("서로 다른 후보를 선택하세요.");
        return 1;
    }

    size_t a = info->candidates.items[left - 1].file_index;
    size_t b = info->candidates.items[right - 1].file_index;
    CompareResult result;

    printf("왼쪽 파일: %s\n오른쪽 파일: %s\n",
           info->files.items[a].path, info->files.items[b].path);

    if (compare_files(info->files.items[a].path,
                      info->files.items[b].path, stdout, &result) == -1) {
        perror("내용 비교 실패");
        return 1;
    }

    printf("비교 결과: %s / 차이가 있는 줄: %zu개\n",
           result.identical ? "동일한 내용" : "다른 내용",
           result.different_lines);
    return 1;
}

int run_precheck_menu(const char *root,
                      const char *directory,
                      const char *initial_name,
                      PrecheckRequest *request)
{
    if (root == NULL || directory == NULL ||
        initial_name == NULL || request == NULL) {
        errno = EINVAL;
        return -1;
    }

    if (request->target_path != NULL || request->source_path != NULL) {
        errno = EINVAL;
        return -1;
    }

    char *name = strdup(initial_name);
    if (name == NULL)
        return -1;

    PrecheckInfo info;
    precheck_info_init(&info);

    int result = -1;

    for (;;) {
        precheck_info_free(&info);

        if (check_before_create(root, directory, name, &info) == -1)
            goto finish;

        show_precheck(&info);

        puts("\n1. 이름 변경");
        puts("2. 빈 파일 생성 요청");
        puts("3. 후보를 원본으로 복사본 생성 요청");
        puts("4. 후보 내용 비교");
        puts("0. 취소");

        size_t choice;
        int status = read_number("선택: ", 0, 4, &choice);

        if (status <= 0) {
            result = status;
            goto finish;
        }

        if (choice == 0) {
            result = 0;
            goto finish;
        }

        if (choice == 4) {
            status = compare_candidate_files(&info);
            if (status <= 0) {
                result = status;
                goto finish;
            }
            continue;
        }

        if (choice == 1) {
            char *new_name = NULL;
            status = read_line("새 파일 이름: ", &new_name);

            if (status == 2)
                continue;

            if (status <= 0) {
                result = status;
                goto finish;
            }

            PrecheckInfo updated;
            precheck_info_init(&updated);

            int checked =
                check_before_create(root, directory, new_name, &updated);
            int saved_errno = errno;

            precheck_info_free(&updated);

            if (checked == -1) {
                free(new_name);
                errno = saved_errno;
                perror("이름 변경 검사 실패");
                continue;
            }

            free(name);
            name = new_name;
            continue;
        }

        if (info.target_exists ||
            info.files.skipped_dirs || info.files.skipped_entries) {
            puts("경로 충돌이나 검사 누락을 해결한 뒤 진행하세요.");
            continue;
        }

        const char *source = NULL;

        if (choice == 3) {
            if (info.candidates.count == 0) {
                puts("복사할 후보가 없습니다.");
                continue;
            }

            size_t selected;
            status = read_number("원본 후보 번호 (0: 돌아가기): ",
                                 0, info.candidates.count, &selected);

            if (status <= 0) {
                result = status;
                goto finish;
            }

            if (selected == 0)
                continue;

            size_t index =
                info.candidates.items[selected - 1].file_index;
            source = info.files.items[index].path;
        }

        printf("\n생성 예정 경로: %s\n", info.target_path);

        if (source != NULL)
            printf("복사할 원본: %s\n", source);
        else
            puts("생성 방식: 빈 파일");

        size_t confirmed;
        status = read_number("이 내용으로 요청 확정? (1: 예, 0: 돌아가기): ",
                             0, 1, &confirmed);

        if (status <= 0) {
            result = status;
            goto finish;
        }

        if (confirmed == 0)
            continue;

        if (save_request(&info, source, request) == -1)
            goto finish;

        result = 1;
        goto finish;
    }

finish:
    {
        int saved_errno = errno;
        precheck_info_free(&info);
        free(name);
        errno = saved_errno;
        return result;
    }
}

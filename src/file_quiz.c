#define _XOPEN_SOURCE 700

#include "file_quiz.h"
#include "scan.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_FILES 200
#define MAX_BYTES 65536
#define MAX_FEATURES 256
#define MAX_QUESTIONS 20
#define MAX_CLUE 80

typedef struct {
    int kind;                   /* 0: 이름(...), 1: 문자열·문장 */
    char text[MAX_CLUE + 1];
    unsigned char present[MAX_FILES];
} Feature;

typedef struct {
    size_t feature;
    int answer;                 /* 1: 예, 2: 아니요, 3: 모름 */
} Answer;

typedef struct {
    FileList files;
    char *contents[MAX_FILES];
    Feature features[MAX_FEATURES];
    size_t feature_count;
    int feature_limit;
} Quiz;

static void print_safe(const char *text)
{
    for (const unsigned char *p = (const unsigned char *)text;
         *p; p++) {
        if (*p == '\n')
            fputs("\\n", stdout);
        else if (*p == '\r')
            fputs("\\r", stdout);
        else if (*p == '\t')
            fputs("\\t", stdout);
        else if (*p < 32 || *p == 127)
            printf("\\x%02X", (unsigned int)*p);
        else
            putchar(*p);
    }
}

/* 입력 성공 1, 입력 종료 0, 오류 -1 */
static int read_input(const char *prompt, char **value)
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
            errno = saved_errno ? saved_errno : EIO;
            return ended ? 0 : -1;
        }

        if (length > 4096 ||
            memchr(line, '\0', (size_t)length) != NULL) {
            free(line);
            puts("입력이 너무 길거나 올바르지 않습니다.");
            continue;
        }

        if (length > 0 && line[length - 1] == '\n')
            line[--length] = '\0';
        if (length > 0 && line[length - 1] == '\r')
            line[--length] = '\0';

        *value = line;
        return 1;
    }
}

static int load_content(const char *path, char **result)
{
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd == -1)
        return -1;

    struct stat info;
    char *buffer = NULL;

    if (fstat(fd, &info) == -1)
        goto fail;

    if (!S_ISREG(info.st_mode)) {
        errno = EINVAL;
        goto fail;
    }

    if (info.st_size > MAX_BYTES) {
        errno = EFBIG;
        goto fail;
    }

    buffer = malloc(MAX_BYTES + 1);
    if (buffer == NULL)
        goto fail;

    size_t used = 0;

    while (used < MAX_BYTES + 1) {
        ssize_t count = read(fd, buffer + used, MAX_BYTES + 1 - used);

        if (count == -1) {
            if (errno == EINTR)
                continue;
            goto fail;
        }

        if (count == 0)
            break;

        used += (size_t)count;
    }

    if (used > MAX_BYTES) {
        errno = EFBIG;
        goto fail;
    }

    if (memchr(buffer, '\0', used) != NULL) {
        errno = EILSEQ;
        goto fail;
    }

    buffer[used] = '\0';

    if (close(fd) == -1) {
        free(buffer);
        return -1;
    }

    *result = buffer;
    return 0;

fail:
    {
        int saved_errno = errno;
        free(buffer);
        close(fd);
        errno = saved_errno;
        return -1;
    }
}

static void add_feature(Quiz *quiz, size_t file,
                        int kind, const char *text, size_t length)
{
    if (length < 2 || length > MAX_CLUE)
        return;

    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c < 32 || c == 127)
            return;
    }

    for (size_t i = 0; i < quiz->feature_count; i++) {
        Feature *feature = &quiz->features[i];

        if (feature->kind == kind &&
            strlen(feature->text) == length &&
            memcmp(feature->text, text, length) == 0) {
            feature->present[file] = 1;
            return;
        }
    }

    if (quiz->feature_count == MAX_FEATURES) {
        quiz->feature_limit = 1;
        return;
    }

    Feature *feature = &quiz->features[quiz->feature_count++];
    feature->kind = kind;
    memcpy(feature->text, text, length);
    feature->text[length] = '\0';
    feature->present[file] = 1;
}

static int excluded_word(const char *text, size_t length)
{
    const char *words[] = {
        "if", "else", "switch", "return", "sizeof", "_Alignof"
    };

    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
        if (strlen(words[i]) == length &&
            memcmp(words[i], text, length) == 0)
            return 1;
    }

    return 0;
}

/* 주석과 문자열 안의 이름은 함수 형태 단서에서 제외 */
static void collect_code_features(Quiz *quiz, size_t file)
{
    const char *p = quiz->contents[file];

    while (*p) {
        if (p[0] == '/' && p[1] == '/') {
            p += 2;
            while (*p && *p != '\n')
                p++;
            continue;
        }

        if (p[0] == '/' && p[1] == '*') {
            p += 2;
            while (*p && !(p[0] == '*' && p[1] == '/'))
                p++;
            if (*p)
                p += 2;
            continue;
        }

        if (*p == '"' || *p == '\'') {
            char quote = *p++;
            const char *start = p;

            while (*p && *p != quote) {
                if (*p == '\\' && p[1])
                    p += 2;
                else
                    p++;
            }

            if (*p == quote) {
                if (quote == '"')
                    add_feature(quiz, file, 1, start,
                                (size_t)(p - start));
                p++;
            }

            continue;
        }

        if (isalpha((unsigned char)*p) || *p == '_') {
            const char *start = p++;

            while (isalnum((unsigned char)*p) || *p == '_')
                p++;

            size_t length = (size_t)(p - start);
            const char *next = p;

            while (isspace((unsigned char)*next))
                next++;

            if (*next == '(' && !excluded_word(start, length))
                add_feature(quiz, file, 0, start, length);

            continue;
        }

        p++;
    }
}

static void collect_text_features(Quiz *quiz, size_t file)
{
    const char *p = quiz->contents[file];

    while (*p) {
        const char *start = p;

        while (*p && *p != '\n')
            p++;

        const char *end = p;

        while (start < end && isspace((unsigned char)*start))
            start++;
        while (end > start && isspace((unsigned char)end[-1]))
            end--;

        add_feature(quiz, file, 1, start, (size_t)(end - start));

        if (*p)
            p++;
    }
}

static size_t candidates(const Quiz *quiz,
                          const unsigned char *base,
                          const Answer *history, size_t history_count,
                          unsigned char *active,
                          unsigned char *asked)
{
    memcpy(active, base, MAX_FILES);
    memset(asked, 0, MAX_FEATURES);

    for (size_t i = 0; i < history_count; i++) {
        const Answer *answer = &history[i];
        const Feature *feature = &quiz->features[answer->feature];
        asked[answer->feature] = 1;

        if (answer->answer == 3)
            continue;

        for (size_t j = 0; j < quiz->files.count; j++) {
            int matches = answer->answer == 1 ?
                          feature->present[j] :
                          !feature->present[j];
            active[j] = active[j] && matches;
        }
    }

    size_t count = 0;
    for (size_t i = 0; i < quiz->files.count; i++)
        count += active[i] != 0;

    return count;
}

static int choose_question(const Quiz *quiz,
                            const unsigned char *active,
                            const unsigned char *asked,
                            size_t remaining)
{
    int best = -1;
    size_t best_balance = 0;

    for (size_t i = 0; i < quiz->feature_count; i++) {
        if (asked[i])
            continue;

        size_t yes = 0;

        for (size_t j = 0; j < quiz->files.count; j++) {
            if (active[j] && quiz->features[i].present[j])
                yes++;
        }

        size_t no = remaining - yes;
        size_t balance = yes < no ? yes : no;

        if (balance == 0)
            continue;

        if (best == -1 || balance > best_balance ||
            (balance == best_balance &&
             quiz->features[i].kind > quiz->features[best].kind)) {
            best = (int)i;
            best_balance = balance;
        }
    }

    return best;
}

static void preview(const char *content)
{
    puts("\n--- 내용 미리 보기: 최대 30줄 ---");

    size_t lines = 0;
    const unsigned char *p = (const unsigned char *)content;

    while (*p && lines < 30) {
        unsigned char c = *p++;

        if (c == '\n') {
            putchar('\n');
            lines++;
        } else if (c == '\t') {
            fputs("    ", stdout);
        } else if (c < 32 || c == 127) {
            printf("\\x%02X", (unsigned int)c);
        } else {
            putchar(c);
        }
    }

    if (*p)
        puts("\n[이후 내용 생략]");

    puts("\n--- 미리 보기 끝 ---");
}

static int quiz_session(Quiz *quiz)
{
    unsigned char base[MAX_FILES] = {0};
    unsigned char active[MAX_FILES];
    unsigned char asked[MAX_FEATURES];
    Answer history[MAX_QUESTIONS];
    size_t history_count = 0;

restart:
    history_count = 0;

    for (;;) {
        char *clue = NULL;
        int status = read_input(
            "\n기억나는 함수·코드·문구"
            " (Enter: 전체 후보, /q: 취소): ", &clue);

        if (status <= 0)
            return status == 0 ? 0 : -1;

        if (strcmp(clue, "/q") == 0) {
            free(clue);
            return 0;
        }

        size_t count = 0;

        for (size_t i = 0; i < quiz->files.count; i++) {
            base[i] = clue[0] == '\0' ||
                      strstr(quiz->contents[i], clue) != NULL;
            count += base[i] != 0;
        }

        free(clue);

        if (count > 0) {
            printf("단서에 맞는 후보: %zu개\n", count);
            break;
        }

        puts("일치하는 파일이 없습니다. 단서를 바꿔주세요.");
    }

    for (;;) {
        size_t remaining = candidates(
            quiz, base, history, history_count, active, asked);

        int question = choose_question(quiz, active, asked, remaining);
        int showing_result = remaining <= 1 ||
                             question < 0 ||
                             history_count == MAX_QUESTIONS;

        if (showing_result) {
            printf("\n남은 후보: %zu개\n", remaining);

            if (remaining > 1)
                puts("질문 한도에 도달했거나 더 구별할 단서가 없습니다.");

            for (size_t i = 0; i < quiz->files.count; i++) {
                if (!active[i])
                    continue;

                printf("[%zu] ", i + 1);
                print_safe(quiz->files.items[i].path);
                putchar('\n');
            }

            puts("번호: 내용 확인 / b: 답변 되돌리기"
                 " / r: 단서 재입력 / 0: 종료");
        } else {
            Feature *feature = &quiz->features[question];

            printf("\n질문 %zu / 남은 후보 %zu개\n",
                   history_count + 1, remaining);

            if (feature->kind == 0) {
                fputs("코드에 '", stdout);
                print_safe(feature->text);
                puts("(...)' 형태가 있었나요?");
            } else {
                fputs("파일에 다음 문구가 있었나요? \"", stdout);
                print_safe(feature->text);
                puts("\"");
            }

            puts("1. 예  2. 아니요  3. 모름"
                 "  b. 되돌리기  r. 단서 재입력  0. 종료");
        }

        char *input = NULL;
        int status = read_input("선택: ", &input);

        if (status <= 0)
            return status == 0 ? 0 : -1;

        if (strcmp(input, "0") == 0) {
            free(input);
            return 0;
        }

        if (strcmp(input, "r") == 0) {
            free(input);
            goto restart;
        }

        if (strcmp(input, "b") == 0) {
            if (history_count > 0)
                history_count--;
            else
                puts("되돌릴 답변이 없습니다.");

            free(input);
            continue;
        }

        if (!showing_result) {
            int answer = strcmp(input, "1") == 0 ? 1 :
                         strcmp(input, "2") == 0 ? 2 :
                         strcmp(input, "3") == 0 ? 3 : 0;

            if (answer == 0) {
                puts("표시된 선택지를 입력하세요.");
            } else {
                history[history_count++] = (Answer){
                    .feature = (size_t)question,
                    .answer = answer
                };
            }

            free(input);
            continue;
        }

        char *end;
        errno = 0;
        unsigned long number = strtoul(input, &end, 10);
        int valid = input[0] >= '0' && input[0] <= '9' &&
                    errno == 0 && *end == '\0' &&
                    number >= 1 && number <= quiz->files.count &&
                    active[number - 1];

        free(input);

        if (!valid) {
            puts("남은 후보의 번호를 입력하세요.");
            continue;
        }

        preview(quiz->contents[number - 1]);

        char *confirm = NULL;
        status = read_input(
            "이 파일을 선택할까요? (1: 선택, 그 외: 후보로 돌아가기): ",
            &confirm);

        if (status <= 0)
            return status == 0 ? 0 : -1;

        int selected = strcmp(confirm, "1") == 0;
        free(confirm);

        if (selected) {
            fputs("선택한 파일: ", stdout);
            print_safe(quiz->files.items[number - 1].path);
            putchar('\n');
            return 0;
        }
    }
}

int run_file_quiz(const char *root)
{
    Quiz *quiz = calloc(1, sizeof(*quiz));
    if (quiz == NULL)
        return -1;

    file_list_init(&quiz->files);
    int result = -1;

    if (scan_directory(root, &quiz->files) == -1)
        goto finish;

    if (quiz->files.skipped_dirs || quiz->files.skipped_entries) {
        puts("탐색하지 못한 항목이 있어 시작하지 않습니다.");
        errno = EIO;
        goto finish;
    }

    if (quiz->files.count > MAX_FILES) {
        puts("현재 최대 200개 파일까지 지원합니다.");
        errno = E2BIG;
        goto finish;
    }

    if (quiz->files.count == 0) {
        puts("검색 대상 파일이 없습니다.");
        result = 0;
        goto finish;
    }

    for (size_t i = 0; i < quiz->files.count; i++) {
        if (load_content(quiz->files.items[i].path,
                         &quiz->contents[i]) == -1) {
            int saved_errno = errno;
            fputs("내용을 읽을 수 없는 파일: ", stdout);
            print_safe(quiz->files.items[i].path);
            puts("\n파일당 64 KiB 이하의 NUL 바이트 없는 파일을 지원합니다.");
            errno = saved_errno;
            goto finish;
        }
    }

    for (size_t i = 0; i < quiz->files.count; i++) {
        const char *extension = strrchr(quiz->files.items[i].name, '.');

        if (extension && strcmp(extension, ".txt") == 0)
            collect_text_features(quiz, i);
        else
            collect_code_features(quiz, i);
    }

    puts("\n=== 파일 스무고개 ===");
    printf("분석한 파일: %zu개\n", quiz->files.count);
    puts("시작 시 읽은 내용을 기준으로 질문합니다.");

    if (quiz->feature_limit)
        puts("질문 단서 256개 한도에 도달했습니다."
             " 일부 구별 단서는 포함되지 않을 수 있습니다.");

    result = quiz_session(quiz);

finish:
    {
        int saved_errno = errno;
        for (size_t i = 0; i < MAX_FILES; i++)
            free(quiz->contents[i]);
        file_list_free(&quiz->files);
        free(quiz);
        errno = saved_errno;
        return result;
    }
}

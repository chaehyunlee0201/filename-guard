#define _XOPEN_SOURCE 700

#include "confusion_map.h"
#include "scan.h"
#include "similarity.h"
#include "compare.h"

#include <errno.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAP_FILE_LIMIT 200

typedef struct {
    size_t left;
    size_t right;
    SimilarityType name_type;
    CompareResult content;
} MapEdge;

static size_t group_root(size_t *parents, size_t index)
{
    while (parents[index] != index) {
        parents[index] = parents[parents[index]];
        index = parents[index];
    }

    return index;
}


/* 반환값: 입력 성공 1, 입력 종료 0, 오류 -1 */
static int read_map_number(FILE *output, const char *prompt,
                           size_t maximum, size_t *number)
{
    for (;;) {
        char *line = NULL;
        size_t capacity = 0;

        fputs(prompt, output);
        fflush(output);

        errno = 0;
        ssize_t length = getline(&line, &capacity, stdin);

        if (length < 0) {
            int saved_errno = errno;
            int ended = feof(stdin);
            free(line);
            errno = saved_errno ? saved_errno : EIO;
            return ended ? 0 : -1;
        }

        if (memchr(line, '\0', (size_t)length) != NULL) {
            free(line);
            fputs("표시된 파일 번호를 입력하세요.\n", output);
            continue;
        }

        char *start = line;
        while (isspace((unsigned char)*start))
            start++;

        char *end = start;
        errno = 0;
        unsigned long value = 0;

        if (isdigit((unsigned char)*start))
            value = strtoul(start, &end, 10);

        int invalid = errno != 0 || end == start;

        while (isspace((unsigned char)*end))
            end++;

        invalid = invalid || *end != '\0' || value > maximum;
        free(line);

        if (invalid) {
            fputs("표시된 파일 번호를 입력하세요.\n", output);
            continue;
        }

        *number = (size_t)value;
        return 1;
    }
}

static int browse_map(const FileList *files, size_t *parents,
                       FILE *output)
{
    fputs("\n같은 그룹에 표시된 파일 번호 두 개를 선택하면"
          " 내용을 비교합니다.\n", output);

    for (;;) {
        size_t left, right;

        int status = read_map_number(
            output, "첫 파일 번호 (0: 지도 종료): ",
            files->count, &left);

        if (status <= 0)
            return status == 0 ? 0 : -1;

        if (left == 0)
            return 0;

        status = read_map_number(
            output, "두 번째 파일 번호 (0: 다시 선택): ",
            files->count, &right);

        if (status <= 0)
            return status == 0 ? 0 : -1;

        if (right == 0)
            continue;

        if (left == right) {
            fputs("서로 다른 파일을 선택하세요.\n", output);
            continue;
        }

        left--;
        right--;

        if (group_root(parents, left) != group_root(parents, right)) {
            fputs("같은 혼동 그룹 안의 파일을 선택하세요.\n", output);
            continue;
        }

        fprintf(output, "\n왼쪽: %s\n오른쪽: %s\n",
                files->items[left].path, files->items[right].path);

        SimilarityType type =
            compare_names(files->items[left].name,
                          files->items[right].name);

        fprintf(output, "이름 관계: %s\n", similarity_label(type));

        CompareResult result;
        if (compare_files(files->items[left].path,
                          files->items[right].path,
                          output, &result) == -1) {
            fprintf(output, "내용 비교 실패: %s\n", strerror(errno));
            continue;
        }

        fprintf(output,
                "\n비교 결과: %s\n"
                "왼쪽 %zu줄 / 오른쪽 %zu줄 / 차이 %zu개\n",
                result.identical ? "동일한 내용" : "다른 내용",
                result.left_lines, result.right_lines,
                result.different_lines);
    }
}

static const char *edge_label(const MapEdge *edge)
{
    if (edge->content.identical) {
        if (edge->name_type == SIM_EXACT)
            return "같은 이름 / 같은 내용";

        return "다른 이름 / 같은 내용";
    }

    if (edge->name_type == SIM_EXACT)
        return "같은 이름 / 다른 내용";

    return "비슷한 이름 / 다른 내용";
}

static int analyze_map(const char *root, FILE *output, int interactive)
{
    if (root == NULL || output == NULL) {
        errno = EINVAL;
        return -1;
    }

    FileList files;
    file_list_init(&files);

    size_t *parents = NULL;
    off_t *sizes = NULL;
    MapEdge *edges = NULL;
    size_t edge_count = 0;
    size_t failed_pairs = 0;
    int status = -1;

    if (scan_directory(root, &files) == -1)
        goto finish;

    fprintf(output, "\n=== 파일 혼동 지도 ===\n");
    fprintf(output, "분석 대상: %zu개\n", files.count);

    if (files.count > MAP_FILE_LIMIT) {
        fprintf(output,
                "현재 분석 한도는 %d개입니다."
                " 더 작은 프로젝트 폴더를 선택하세요.\n",
                MAP_FILE_LIMIT);
        errno = E2BIG;
        goto finish;
    }

    if (files.count > 0) {
        parents = malloc(files.count * sizeof(*parents));
        sizes = malloc(files.count * sizeof(*sizes));

        if (parents == NULL || sizes == NULL)
            goto finish;
    }

    size_t max_edges = files.count < 2 ? 0 :
                       files.count * (files.count - 1) / 2;

    if (max_edges > 0) {
        edges = malloc(max_edges * sizeof(*edges));
        if (edges == NULL)
            goto finish;
    }

    for (size_t i = 0; i < files.count; i++) {
        struct stat info;

        if (lstat(files.items[i].path, &info) == -1)
            goto finish;

        if (!S_ISREG(info.st_mode)) {
            fprintf(output,
                    "분석 중 파일 종류가 변경됐습니다: %s\n",
                    files.items[i].path);
            errno = EINVAL;
            goto finish;
        }

        parents[i] = i;
        sizes[i] = info.st_size;
    }

    for (size_t i = 0; i < files.count; i++) {
        for (size_t j = i + 1; j < files.count; j++) {
            SimilarityType type =
                compare_names(files.items[i].name,
                              files.items[j].name);

            if (type == SIM_NONE && sizes[i] != sizes[j])
                continue;

            CompareResult result;

            if (compare_files(files.items[i].path,
                              files.items[j].path,
                              NULL, &result) == -1) {
                int saved_errno = errno;
                fprintf(output,
                        "[비교 누락]\n  %s\n  %s\n  이유: %s\n",
                        files.items[i].path,
                        files.items[j].path,
                        strerror(saved_errno));
                failed_pairs++;
                continue;
            }

            if (type == SIM_NONE && !result.identical)
                continue;

            edges[edge_count++] = (MapEdge){
                .left = i,
                .right = j,
                .name_type = type,
                .content = result
            };

            size_t left_root = group_root(parents, i);
            size_t right_root = group_root(parents, j);
            parents[right_root] = left_root;
        }
    }

    size_t group_count = 0;
    size_t grouped_files = 0;

    for (size_t i = 0; i < files.count; i++) {
        if (group_root(parents, i) != i)
            continue;

        size_t members = 0;

        for (size_t j = 0; j < files.count; j++) {
            if (group_root(parents, j) == i)
                members++;
        }

        if (members < 2)
            continue;

        group_count++;
        grouped_files += members;

        fprintf(output, "\n혼동 그룹 %zu: %zu개 파일\n",
                group_count, members);

        for (size_t j = 0; j < files.count; j++) {
            if (group_root(parents, j) == i)
                fprintf(output, "  [%zu] %s\n",
                        j + 1, files.items[j].path);
        }

        fputs("직접 연결된 파일과 이유:\n", output);

        for (size_t j = 0; j < edge_count; j++) {
            const MapEdge *edge = &edges[j];

            if (group_root(parents, edge->left) != i)
                continue;

            fprintf(output, "  [%zu] <-> [%zu] %s",
                    edge->left + 1, edge->right + 1,
                    edge_label(edge));

            if (edge->name_type != SIM_NONE)
                fprintf(output, " (%s)",
                        similarity_label(edge->name_type));

            if (!edge->content.identical)
                fprintf(output, " / 같은 줄 번호 기준 차이 %zu개",
                        edge->content.different_lines);

            fputc('\n', output);
        }
    }

    fprintf(output,
            "\n혼동 그룹: %zu개\n"
            "그룹에 포함된 파일: %zu개\n"
            "직접 연결: %zu개\n",
            group_count, grouped_files, edge_count);

    if (group_count == 0)
        fputs("확인된 혼동 그룹이 없습니다.\n", output);
    else
        fputs("같은 그룹이어도 모든 파일 쌍이 직접 유사한 것은 아닙니다.\n",
              output);

    if (failed_pairs || files.skipped_dirs || files.skipped_entries) {
        fprintf(output,
                "[분석 미완료] 비교 누락 %zu쌍,"
                " 탐색 누락 폴더 %zu개, 항목 %zu개\n",
                failed_pairs, files.skipped_dirs,
                files.skipped_entries);
        errno = EIO;
        goto finish;
    }

    if (interactive && group_count > 0) {
        if (browse_map(&files, parents, output) == -1)
            goto finish;
    }

    if (ferror(output)) {
        errno = EIO;
        goto finish;
    }

    status = 0;

finish:
    {
        int saved_errno = errno;
        free(edges);
        free(sizes);
        free(parents);
        file_list_free(&files);
        errno = saved_errno;
        return status;
    }
}


int show_confusion_map(const char *root, FILE *output)
{
    return analyze_map(root, output, 0);
}

int run_confusion_map_menu(const char *root, FILE *output)
{
    return analyze_map(root, output, 1);
}

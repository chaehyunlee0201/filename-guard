#include "search.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "사용법: %s <폴더> <파일 이름>\n", argv[0]);
        return EXIT_FAILURE;
    }

    FileList files;
    CandidateList candidates = {0};
    file_list_init(&files);

    if (scan_directory(argv[1], &files) == -1) {
        perror("폴더 탐색 실패");
        file_list_free(&files);
        return EXIT_FAILURE;
    }

    if (find_candidates(&files, argv[2], &candidates) == -1) {
        perror("후보 검색 실패");
        file_list_free(&files);
        return EXIT_FAILURE;
    }

    printf("검색 이름: %s\n", argv[2]);
    printf("검색 대상: %zu개\n\n", files.count);

    for (size_t i = 0; i < candidates.count; i++) {
        const Candidate *candidate = &candidates.items[i];
        const FileEntry *file = &files.items[candidate->file_index];

        printf("%zu. [%s] %s\n",
               i + 1, similarity_label(candidate->type), file->path);
    }

    if (candidates.count == 0)
        printf("유사한 이름의 파일이 없습니다.\n");

    printf("\n유사 후보: %zu개\n", candidates.count);

    int incomplete = files.skipped_dirs > 0 ||
                     files.skipped_entries > 0;

    if (incomplete) {
        fprintf(stderr,
                "일부 항목을 확인하지 못했습니다."
                " 폴더 %zu개, 항목 %zu개\n",
                files.skipped_dirs, files.skipped_entries);
    }

    candidate_list_free(&candidates);
    file_list_free(&files);

    return incomplete ? EXIT_FAILURE : EXIT_SUCCESS;
}

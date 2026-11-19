#include "precheck.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    if (argc != 4) {
        fprintf(stderr,
                "사용법: %s <프로젝트 폴더> <생성 폴더> <파일 이름>\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    PrecheckInfo info;
    precheck_info_init(&info);

    if (check_before_create(argv[1], argv[2], argv[3], &info) == -1) {
        perror("생성 전 검사 실패");
        precheck_info_free(&info);
        return EXIT_FAILURE;
    }

    printf("생성 예정 경로: %s\n\n", info.target_path);

    for (size_t i = 0; i < info.candidates.count; i++) {
        const Candidate *candidate = &info.candidates.items[i];
        const FileEntry *file =
            &info.files.items[candidate->file_index];

        printf("%zu. [%s] %s\n",
               i + 1, similarity_label(candidate->type), file->path);
    }

    printf("\n유사 후보: %zu개\n", info.candidates.count);

    int incomplete = info.files.skipped_dirs > 0 ||
                     info.files.skipped_entries > 0;

    if (incomplete) {
        fprintf(stderr,
                "검사 불완전: 확인하지 못한 폴더 %zu개, 항목 %zu개\n",
                info.files.skipped_dirs, info.files.skipped_entries);
    }

    if (info.target_exists) {
        printf("생성 불가: 해당 경로에 기존 항목이 있습니다.\n");
    } else if (incomplete) {
        printf("검사를 완료하지 못해 생성 판단을 보류합니다.\n");
    } else {
        printf("경로 충돌 없음. 유사 후보를 확인한 뒤 진행할 수 있습니다.\n");
    }

    printf("이 프로그램은 검사만 하며 파일을 생성하지 않습니다.\n");

    int blocked = info.target_exists || incomplete;
    precheck_info_free(&info);

    return blocked ? EXIT_FAILURE : EXIT_SUCCESS;
}

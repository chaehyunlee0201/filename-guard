#include "scan.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "사용법: %s <탐색할 폴더>\n", argv[0]);
        return EXIT_FAILURE;
    }

    FileList files;
    file_list_init(&files);

    if (scan_directory(argv[1], &files) == -1) {
        perror("폴더 탐색 실패");
        file_list_free(&files);
        return EXIT_FAILURE;
    }

    for (size_t i = 0; i < files.count; i++)
        printf("%zu. %s\n", i + 1, files.items[i].path);

    printf("\n찾은 파일: %zu개\n", files.count);

    int incomplete = files.skipped_dirs > 0 ||
                     files.skipped_entries > 0;

    if (incomplete) {
        fprintf(stderr,
                "일부 항목을 확인하지 못했습니다."
                " 폴더 %zu개, 항목 %zu개\n",
                files.skipped_dirs, files.skipped_entries);
    }

    file_list_free(&files);
    return incomplete ? EXIT_FAILURE : EXIT_SUCCESS;
}

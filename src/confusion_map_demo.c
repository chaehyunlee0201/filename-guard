#include "confusion_map.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "사용법: %s <프로젝트 폴더>\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (show_confusion_map(argv[1], stdout) == -1) {
        perror("혼동 지도 분석 실패 또는 미완료");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

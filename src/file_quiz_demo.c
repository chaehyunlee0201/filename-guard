#include "file_quiz.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "사용법: %s <프로젝트 폴더>\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (run_file_quiz(argv[1]) == -1) {
        perror("파일 스무고개 실패");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

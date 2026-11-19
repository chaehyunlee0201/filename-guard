#include "file_ops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char *argv[])
{
    int result;
    const char *target;

    if (argc == 3 && strcmp(argv[1], "empty") == 0) {
        target = argv[2];
        result = create_empty_file(target);
    } else if (argc == 4 && strcmp(argv[1], "copy") == 0) {
        target = argv[3];
        result = copy_file_exclusive(argv[2], target);
    } else {
        fprintf(stderr,
                "사용법:\n"
                "  %s empty <생성 경로>\n"
                "  %s copy <원본 경로> <생성 경로>\n",
                argv[0], argv[0]);
        return EXIT_FAILURE;
    }

    if (result == -1) {
        perror("파일 작업 실패");
        return EXIT_FAILURE;
    }

    printf("파일 생성 완료: %s\n", target);
    return EXIT_SUCCESS;
}

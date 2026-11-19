#include "compare.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "사용법: %s <왼쪽 파일> <오른쪽 파일>\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    CompareResult result;

    if (compare_files(argv[1], argv[2], stdout, &result) == -1) {
        perror("내용 비교 실패");
        return EXIT_FAILURE;
    }

    printf("\n비교 결과: %s\n",
           result.identical ? "동일한 내용" : "다른 내용");
    printf("왼쪽 파일: %zu줄\n", result.left_lines);
    printf("오른쪽 파일: %zu줄\n", result.right_lines);
    printf("차이가 있는 줄: %zu개\n", result.different_lines);

    return EXIT_SUCCESS;
}

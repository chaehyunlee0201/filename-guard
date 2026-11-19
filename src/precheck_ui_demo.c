#include "precheck_ui.h"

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

    PrecheckRequest request;
    precheck_request_init(&request);

    int result = run_precheck_menu(
        argv[1], argv[2], argv[3], &request);

    if (result == -1) {
        perror("생성 전 검사 오류");
    } else if (result == 0) {
        puts("\n요청을 취소했습니다. 파일은 생성되지 않았습니다.");
    } else {
        printf("\n생성 요청 확정: %s\n", request.target_path);

        if (request.mode == PRECHECK_COPY)
            printf("복사할 원본: %s\n", request.source_path);
        else
            puts("생성 방식: 빈 파일");

        puts("실제 생성 함수는 아직 연결하지 않아 파일은 생성되지 않았습니다.");
    }

    precheck_request_free(&request);
    return result == -1 ? EXIT_FAILURE : EXIT_SUCCESS;
}

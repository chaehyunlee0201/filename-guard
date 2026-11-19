#define _XOPEN_SOURCE 700

#include "relations.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char *argv[])
{
    int adding = argc == 5 && strcmp(argv[2], "add") == 0;
    int showing = argc == 4 && strcmp(argv[2], "show") == 0;

    if (!adding && !showing) {
        fprintf(stderr,
                "사용법:\n"
                "  %s <기록 파일> add <원본> <수정본>\n"
                "  %s <기록 파일> show <조회 파일>\n",
                argv[0], argv[0]);
        return EXIT_FAILURE;
    }

    RelationList list;
    relation_list_init(&list);

    if (relations_load(argv[1], &list) == -1) {
        perror("관계 불러오기 실패");
        relation_list_free(&list);
        return EXIT_FAILURE;
    }

    int status = EXIT_FAILURE;

    if (adding) {
        int added = relation_add(&list, argv[3], argv[4]);

        if (added == -1) {
            perror("관계 등록 실패");
        } else if (added == 1) {
            printf("이미 등록된 관계입니다. 총 %zu개\n", list.count);
            status = EXIT_SUCCESS;
        } else if (relations_save(argv[1], &list) == -1) {
            perror("관계 저장 실패");
        } else {
            printf("관계 등록 완료. 총 %zu개\n", list.count);
            status = EXIT_SUCCESS;
        }
    } else {
        char *path = realpath(argv[3], NULL);

        if (path == NULL &&
            (errno == ENOENT || errno == ENOTDIR) &&
            argv[3][0] == '/') {
            path = strdup(argv[3]);
        }

        if (path == NULL) {
            perror("조회 경로 확인 실패");
        } else {
            if (relations_show(&list, path, stdout) == -1)
                perror("관계 조회 실패");
            else
                status = EXIT_SUCCESS;

            free(path);
        }
    }

    relation_list_free(&list);
    return status;
}

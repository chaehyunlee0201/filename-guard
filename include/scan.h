#ifndef FILENAME_GUARD_SCAN_H
#define FILENAME_GUARD_SCAN_H

#include <stddef.h>

/* 검색 대상으로 수집한 파일 하나 */
typedef struct {
    char *path;                  /* 파일의 전체 경로 */
    char *name;                  /* 폴더를 제외한 파일 이름 */
} FileEntry;

/* 파일 개수에 맞춰 크기를 늘리는 목록 */
typedef struct {
    FileEntry *items;
    size_t count;
    size_t capacity;
    size_t skipped_dirs;         /* 접근하지 못한 하위 폴더 수 */
    size_t skipped_entries;      /* 정보를 확인하지 못한 항목 수 */
} FileList;

/* 목록을 사용하기 전에 초기화 */
void file_list_init(FileList *list);

/* 목록과 목록에 저장된 문자열의 메모리 해제 */
void file_list_free(FileList *list);

/*
 * root와 하위 폴더에서 .c, .h, .txt 일반 파일을 수집.
 * 심볼릭 링크는 따라가지 않으며 .git 폴더는 제외.
 * 결과는 경로순으로 정렬.
 *
 * list는 초기화된 빈 목록이어야 함.
 * 반환값: 0 = 탐색 완료, -1 = 탐색을 끝낼 수 없는 오류.
 * 일부 하위 항목을 건너뛴 경우 skipped_*에 개수를 기록.
 */
int scan_directory(const char *root, FileList *list);

#endif

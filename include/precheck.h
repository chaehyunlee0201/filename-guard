#ifndef FILENAME_GUARD_PRECHECK_H
#define FILENAME_GUARD_PRECHECK_H

#include "search.h"

typedef struct {
    char *target_path;
    int target_exists;
    FileList files;
    CandidateList candidates;
} PrecheckInfo;

void precheck_info_init(PrecheckInfo *info);
void precheck_info_free(PrecheckInfo *info);

/*
 * root: 검색할 프로젝트 폴더
 * directory: 새 파일을 만들 기존 폴더. root 내부여야 함.
 * name: 경로를 제외한 새 파일 이름. .c, .h, .txt만 허용.
 * info: 초기화된 빈 검사 결과
 *
 * 생성 예정 경로의 존재 여부와 유사 후보를 조사한다.
 * 파일을 생성하거나 기존 파일을 수정하지 않는다.
 *
 * 반환값: 검사 성공 0, 오류 -1.
 * 성공해도 target_exists가 1이면 해당 경로에 생성 불가.
 * 탐색 누락 여부는 files.skipped_*로 확인한다.
 *
 * 존재 여부는 검사 시점의 결과이므로 실제 생성 함수에서도
 * O_CREAT | O_EXCL로 덮어쓰기를 방지해야 한다.
 */
int check_before_create(const char *root,
                        const char *directory,
                        const char *name,
                        PrecheckInfo *info);

#endif

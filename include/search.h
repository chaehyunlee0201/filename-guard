#ifndef FILENAME_GUARD_SEARCH_H
#define FILENAME_GUARD_SEARCH_H

#include "scan.h"
#include "similarity.h"

typedef struct {
    size_t file_index;
    SimilarityType type;
} Candidate;

typedef struct {
    Candidate *items;
    size_t count;
} CandidateList;

/*
 * files에서 name과 비슷한 이름의 파일을 찾는다.
 * result는 {0}으로 초기화한 빈 목록이어야 한다.
 * 반환값: 성공 0, 오류 -1.
 *
 * 후보는 동일 이름, 접미사 차이, 한 글자 차이 순서로 정렬.
 * file_index는 원본 FileList의 항목 번호이므로,
 * 결과를 사용하는 동안 FileList를 유지해야 한다.
 */
int find_candidates(const FileList *files, const char *name,
                    CandidateList *result);

void candidate_list_free(CandidateList *list);

#endif

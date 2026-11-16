#ifndef FILENAME_GUARD_SIMILARITY_H
#define FILENAME_GUARD_SIMILARITY_H

typedef enum {
    SIM_NONE = 0,
    SIM_EXACT,
    SIM_SUFFIX,
    SIM_ONE_EDIT
} SimilarityType;

/*
 * 경로를 제외한 파일 이름 두 개를 비교한다.
 * 확장자가 다르면 SIM_NONE을 반환한다.
 * 대소문자를 구분하며 영문·숫자 파일명을 기준으로 한다.
 *
 * 접미사: _final, _v숫자
 * 한 글자 차이: 추가, 삭제, 교체 중 한 번
 */
SimilarityType compare_names(const char *a, const char *b);

/* 비교 결과를 화면에 표시할 설명으로 변환 */
const char *similarity_label(SimilarityType type);

#endif

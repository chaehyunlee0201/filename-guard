#ifndef FILENAME_GUARD_COMPARE_H
#define FILENAME_GUARD_COMPARE_H

#include <stddef.h>
#include <stdio.h>

typedef struct {
    int identical;
    size_t left_lines;
    size_t right_lines;
    size_t different_lines;
} CompareResult;

/*
 * 두 일반 파일을 같은 줄 번호 기준으로 비교한다.
 * 줄바꿈 유무를 포함해 바이트가 같아야 동일한 내용으로 판단한다.
 *
 * 한쪽에만 있는 줄도 다른 줄로 계산한다.
 * 줄 추가·삭제 위치를 찾아 정렬하는 방식은 사용하지 않는다.
 *
 * output이 NULL이면 차이를 출력하지 않고 결과만 구한다.
 * output이 있으면 다른 줄의 번호와 내용을 출력한다.
 *
 * 반환값: 비교 성공 0, 오류 -1.
 * 성공한 경우에만 result를 사용한다.
 * 파일이 같은지는 반환값이 아니라 result->identical로 확인한다.
 */
int compare_files(const char *left_path,
                  const char *right_path,
                  FILE *output,
                  CompareResult *result);

#endif

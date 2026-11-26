#ifndef FILENAME_GUARD_CONFUSION_MAP_H
#define FILENAME_GUARD_CONFUSION_MAP_H

#include <stdio.h>

/*
 * 프로젝트의 .c, .h, .txt 파일을 분석해 혼동 그룹을 출력한다.
 * 파일을 생성하거나 수정하지 않는다.
 *
 * 같은 그룹의 모든 파일이 서로 직접 유사한 것은 아니다.
 * 직접 연결된 파일 쌍과 연결 이유를 별도로 표시한다.
 *
 * 반환값: 전체 분석 성공 0, 오류 또는 분석 누락 -1.
 */
int show_confusion_map(const char *root, FILE *output);

/* 혼동 지도를 출력하고 같은 그룹의 파일을 선택해 비교한다. */
int run_confusion_map_menu(const char *root, FILE *output);

#endif

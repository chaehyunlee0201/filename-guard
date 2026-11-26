
#ifndef FILENAME_GUARD_VISUALIZATION_H
#define FILENAME_GUARD_VISUALIZATION_H

#include <stdio.h>
#include "relations.h"

/* 지정한 폴더의 파일 구조를 트리 형태로 출력 */
int visualization_print_tree(const char *directory, FILE *output);

/* 저장된 파일 관계를 시각적으로 출력 */
int visualization_print_relations(const RelationList *list, FILE *output);

#endif

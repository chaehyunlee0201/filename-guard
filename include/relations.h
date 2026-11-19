#ifndef FILENAME_GUARD_RELATIONS_H
#define FILENAME_GUARD_RELATIONS_H

#include <stddef.h>
#include <stdio.h>

typedef struct {
    char *source;
    char *target;
} FileRelation;

typedef struct {
    FileRelation *items;
    size_t count;
    size_t capacity;
} RelationList;

void relation_list_init(RelationList *list);
void relation_list_free(RelationList *list);

/*
 * 기존 일반 파일 두 개의 절대 경로를 구해 관계를 등록한다.
 * 실제 복사는 하지 않으며, 복사가 성공한 뒤 호출한다.
 * 같은 경로끼리의 관계는 허용하지 않는다.
 *
 * 반환값: 새 등록 0, 이미 등록된 관계 1, 오류 -1.
 */
int relation_add(RelationList *list,
                 const char *source, const char *target);

/*
 * 초기화된 빈 목록에 저장된 관계를 불러온다.
 * 기록 파일이 없으면 빈 목록으로 성공한다.
 * 원본이나 수정본이 삭제됐어도 저장된 관계는 유지한다.
 * 반환값: 성공 0, 오류 -1.
 */
int relations_load(const char *storage_path, RelationList *list);

/*
 * 임시 파일을 작성한 뒤 교체하는 방식으로 관계를 저장한다.
 * 부모 폴더는 이미 존재해야 한다.
 * 반환값: 성공 0, 오류 -1.
 */
int relations_save(const char *storage_path,
                   const RelationList *list);

/*
 * 기록된 절대 경로를 기준으로 원본과 후속 파일을 조회한다.
 * 반환값: 성공 0, 오류 -1.
 */
int relations_show(const RelationList *list,
                   const char *path, FILE *output);

#endif

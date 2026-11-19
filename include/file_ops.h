#ifndef FILENAME_GUARD_FILE_OPS_H
#define FILENAME_GUARD_FILE_OPS_H

/*
 * 지정한 경로에 빈 파일을 생성한다.
 * 부모 폴더는 이미 존재해야 한다.
 * 경로에 기존 항목이 있으면 덮어쓰지 않는다.
 *
 * 반환값: 성공 0, 실패 -1. 실패 원인은 errno에 저장한다.
 */
int create_empty_file(const char *path);

/*
 * 원본의 내용을 새 파일로 복사한다.
 * 원본은 심볼릭 링크가 아닌 일반 파일이어야 한다.
 * 대상 경로에 기존 항목이 있으면 덮어쓰지 않는다.
 * 복사 도중 실패하면 이번에 만든 대상 파일의 삭제를 시도한다.
 *
 * 반환값: 성공 0, 실패 -1. 실패 원인은 errno에 저장한다.
 */
int copy_file_exclusive(const char *source, const char *target);

#endif

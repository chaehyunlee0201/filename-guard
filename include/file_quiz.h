#ifndef FILENAME_GUARD_FILE_QUIZ_H
#define FILENAME_GUARD_FILE_QUIZ_H

/*
 * 기억 단서로 후보를 추린 뒤 내용 차이에 관한 질문을 한다.
 * 파일을 수정하지 않는다.
 *
 * 최대 200개 파일, 파일당 64 KiB, 질문 단서 256개.
 * 파일은 시작 시 읽은 내용을 기준으로 분석한다.
 *
 * 반환값: 정상 종료·취소 0, 오류 -1.
 */
int run_file_quiz(const char *root);

#endif

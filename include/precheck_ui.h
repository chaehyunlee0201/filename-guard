#ifndef FILENAME_GUARD_PRECHECK_UI_H
#define FILENAME_GUARD_PRECHECK_UI_H

typedef enum {
    PRECHECK_EMPTY,
    PRECHECK_COPY
} PrecheckMode;

typedef struct {
    PrecheckMode mode;
    char *target_path;
    char *source_path;
} PrecheckRequest;

void precheck_request_init(PrecheckRequest *request);
void precheck_request_free(PrecheckRequest *request);

/*
 * 생성 전 검사 결과를 표시하고 사용자 선택을 받는다.
 * 이름을 변경하면 새 이름으로 다시 검사한다.
 *
 * 반환값:
 *  1: 생성 요청 확정
 *  0: 사용자 취소 또는 입력 종료
 * -1: 처리 오류
 *
 * request는 초기화된 빈 상태여야 한다.
 * 반환값이 1이면 target_path에 생성 예정 경로를 저장한다.
 * 복사본을 선택한 경우 source_path에 원본 경로도 저장한다.
 * 이 함수 자체는 파일을 생성하지 않는다.
 */
int run_precheck_menu(const char *root,
                      const char *directory,
                      const char *initial_name,
                      PrecheckRequest *request);

#endif

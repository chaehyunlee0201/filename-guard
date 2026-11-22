//실시간 감시 기능을 독립적으로 테스트하기 위한 프로그램

#include "watcher.h"

#include <stdio.h>

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr,
                "사용법: %s <감시할 폴더>\n",
                argv[0]);
        return 1;
    }

    return watch_directory(argv[1]) == -1 ? 1 : 0;
}

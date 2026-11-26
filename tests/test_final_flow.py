from pathlib import Path
import errno
import os
import pty
import selectors
import subprocess
import tempfile
import time

PROJECT = Path(__file__).resolve().parent.parent
PROGRAM = Path(
    os.environ.get("FG_TEST_PROGRAM", str(PROJECT / "build/filename_guard"))
).resolve()


def run_menu(values):
    result = subprocess.run(
        [str(PROGRAM)],
        input="\n".join(map(str, values)) + "\n",
        capture_output=True,
        text=True,
        timeout=20
    )
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    return output


def prepare(root):
    (root / "lab").mkdir()
    (root / "submit").mkdir()
    original = root / "lab/end.c"
    modified = root / "lab/end_final.c"
    original.write_text("int n = 3;\n")
    modified.write_text("int n = 41;\n")
    return original, modified


def snapshot(root):
    return {
        str(path.relative_to(root)): path.read_bytes()
        for path in root.rglob("*")
        if path.is_file()
    }


def test_complete_flow(root):
    original, modified = prepare(root)
    target = root / "submit/end.c"

    output = run_menu([
        "1", root, "end.c",
        "2", root, root / "submit", "notes.txt", "2", "1",
        "2", root, root / "submit", "end.c", "3", "1", "1", "1",
        "3", original, modified,
        "4", root, target,
        "6", root, "0",
        "7", root, "41", "2", "1",
        "8", root,
        "0"
    ])

    assert (root / "submit/notes.txt").read_bytes() == b"", output
    assert target.read_bytes() == original.read_bytes(), output
    assert original.read_text() == "int n = 3;\n", output
    assert modified.read_text() == "int n = 41;\n", output

    for text in [
        "유사 후보: 2개",
        "빈 파일 생성 완료",
        "복사본 생성 완료",
        "원본과 수정본 관계를 저장했습니다.",
        "비교 결과: 다른 내용",
        f"등록된 원본: {original}",
        "=== 파일 혼동 지도 ===",
        f"선택한 파일: {modified}",
        "=== 프로젝트 폴더 구조 ===",
        "=== 파일 관계도 ==="
    ]:
        assert text in output, output

    assert (root / ".filename_guard/relations.db").is_file(), output
    assert output.count("=== Filename Guard ===") == 9, output


def test_restart_and_deleted_source(root):
    original, modified = prepare(root)
    target = root / "submit/end.c"

    run_menu([
        "2", root, root / "submit", "end.c",
        "3", "1", "1", "1", "0"
    ])

    storage = root / ".filename_guard/relations.db"
    saved_record = storage.read_bytes()
    copied_content = target.read_bytes()

    original.unlink()

    output = run_menu([
        "4", root, target,
        "8", root,
        "0"
    ])

    assert f"등록된 원본: {original}" in output, output
    assert f"{original} [삭제됨]" in output, output
    assert str(target) in output, output
    assert storage.read_bytes() == saved_record, output
    assert target.read_bytes() == copied_content, output


def test_read_only_menus(root):
    original, modified = prepare(root)
    before = snapshot(root)

    output = run_menu([
        "1", root, "end.c",
        "3", original, modified,
        "4", root, original,
        "6", root, "0",
        "7", root, "41", "2", "1",
        "8", root,
        "0"
    ])

    assert snapshot(root) == before, output
    assert not (root / ".filename_guard").exists(), output
    assert output.count("=== Filename Guard ===") == 7, output


def test_error_recovery(root):
    missing = root / "missing"

    output = run_menu([
        "abc",
        "1", missing, "end.c",
        "2", missing, missing, "end.c",
        "3", missing / "a.c", missing / "b.c",
        "4", missing, missing / "end.c",
        "5", missing,
        "6", missing,
        "7", missing,
        "8", missing,
        "0"
    ])

    for text in [
        "메뉴에 표시된 번호를 입력하세요.",
        "폴더 탐색 실패",
        "프로젝트 경로 확인 실패",
        "내용 비교 실패",
        "감시가 오류로 종료",
        "혼동 지도 분석 실패",
        "파일 스무고개 실패"
    ]:
        assert text in output, output

    assert output.count("=== Filename Guard ===") == 10, output
    assert not missing.exists(), output


def test_live_watch(root):
    master, slave = pty.openpty()
    process = None
    selector = selectors.DefaultSelector()
    received = bytearray()

    def output():
        return received.decode("utf-8", errors="replace")

    def wait_for(text, count=1):
        deadline = time.monotonic() + 8

        while output().count(text) < count:
            if time.monotonic() >= deadline:
                raise AssertionError(
                    f"대기 시간 초과: {text}\n{output()}"
                )

            events = selector.select(timeout=0.2)

            for key, mask in events:
                try:
                    data = os.read(master, 65536)
                except OSError as error:
                    if error.errno == errno.EIO:
                        raise AssertionError(output()) from error
                    raise

                if not data:
                    raise AssertionError(output())

                received.extend(data)

    def send(text):
        process.stdin.write(text)
        process.stdin.flush()

    try:
        # 출력은 가상 터미널로 받아 시작·이벤트 메시지를 즉시 확인한다.
        process = subprocess.Popen(
            [str(PROGRAM)],
            stdin=subprocess.PIPE,
            stdout=slave,
            stderr=slave,
            text=True
        )
        os.close(slave)
        slave = None
        selector.register(master, selectors.EVENT_READ)

        send(f"5\n{root}\n")
        wait_for("감시 시작:")

        original = root / "end.c"
        original.write_text("first\n")
        wait_for(f"[생성] {original}")

        with original.open("a") as file:
            file.write("second\n")
        wait_for(f"[수정] {original}")

        copied = root / "end_final.c"
        copied.write_bytes(original.read_bytes())
        wait_for("[유사 파일 경고]")

        sub = root / "sub"
        sub.mkdir()
        wait_for(f"[폴더 감시 등록] {sub}")

        note = sub / "note.txt"
        note.write_text("nested\n")
        wait_for(f"[생성] {note}")

        renamed = root / "renamed"
        sub.rename(renamed)
        wait_for(f"[이동/이름 변경 후] {renamed}")

        moved_note = renamed / "note.txt"
        with moved_note.open("a") as file:
            file.write("after move\n")
        wait_for(f"[수정] {moved_note}")

        copied.unlink()
        wait_for(f"[삭제] {copied}")

        send("q\n")
        wait_for("=== Filename Guard ===", count=2)

        # 같은 프로그램에서 감시를 다시 시작하고,
        # 파일 변경 없이도 종료되는지 확인한다.
        send(f"5\n{root}\n")
        wait_for("감시 시작:", count=2)
        send("q\n")
        wait_for("=== Filename Guard ===", count=3)

        send("0\n")
        wait_for("프로그램을 종료합니다.")
        assert process.wait(timeout=5) == 0, output()

    finally:
        if process is not None:
            if process.poll() is None:
                process.kill()
            process.wait()
            if process.stdin is not None:
                process.stdin.close()

        selector.close()
        os.close(master)
        if slave is not None:
            os.close(slave)


tests = [
    ("공백·한글 경로에서 주요 메뉴 연속 실행과 실제 생성·복사",
     test_complete_flow),
    ("재실행 후 관계 유지와 삭제된 원본 표시",
     test_restart_and_deleted_source),
    ("조회 기능 실행 후 파일·기록 무변경",
     test_read_only_menus),
    ("잘못된 입력·없는 경로 처리 후 메뉴 복귀",
     test_error_recovery),
    ("실제 파일 변화·폴더 이동 감시와 반복 시작·종료",
     test_live_watch)
]

failed = 0

with tempfile.TemporaryDirectory(prefix="fg-final-") as directory:
    base = Path(directory)

    for index, (name, test) in enumerate(tests):
        root = base / f"case-{index} 한글 공백"
        root.mkdir()

        try:
            test(root)
            print(f"통과: {name}", flush=True)
        except Exception as error:
            failed += 1
            print(f"실패: {name}\n{error}", flush=True)

print(f"\n전체 흐름 검사: {len(tests) - failed}/{len(tests)} 통과")
raise SystemExit(1 if failed else 0)

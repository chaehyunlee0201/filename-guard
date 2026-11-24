from pathlib import Path
import subprocess
import tempfile

PROJECT = Path(__file__).resolve().parent.parent
DEMO = PROJECT / "build/confusion_map_demo"
PROGRAM = PROJECT / "build/filename_guard"


def run_demo(root):
    return subprocess.run(
        [str(DEMO), str(root)],
        capture_output=True, text=True, timeout=15
    )


def check_demo(files, expected, success=True):
    with tempfile.TemporaryDirectory(prefix="fg-map-test-") as directory:
        root = Path(directory)

        for name, content in files.items():
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)

        result = run_demo(root)
        output = result.stdout + result.stderr

        assert (result.returncode == 0) == success, output

        for text in expected:
            assert text in output, output


def empty_folder():
    check_demo({}, ["분석 대상: 0개", "혼동 그룹: 0개"])


def same_name_same_content():
    check_demo(
        {"a/end.c": b"hello\n", "b/end.c": b"hello\n"},
        ["같은 이름 / 같은 내용", "직접 연결: 1개"]
    )


def same_name_different_content():
    check_demo(
        {"a/end.c": b"left\n", "b/end.c": b"right\n"},
        ["같은 이름 / 다른 내용", "혼동 그룹: 1개"]
    )


def unrelated_names_same_content():
    check_demo(
        {"apple.txt": b"hello\n", "zebra.txt": b"hello\n"},
        ["다른 이름 / 같은 내용", "그룹에 포함된 파일: 2개"]
    )


def same_size_different_content():
    check_demo(
        {"apple.txt": b"aaa\n", "zebra.txt": b"bbb\n"},
        ["혼동 그룹: 0개", "직접 연결: 0개"]
    )


def indirect_group():
    check_demo(
        {
            "aaa.c": b"first\n",
            "aba.c": b"second\n",
            "abb.c": b"third\n"
        },
        [
            "혼동 그룹: 1개",
            "그룹에 포함된 파일: 3개",
            "직접 연결: 2개"
        ]
    )


def final_newline():
    check_demo(
        {"a/end.c": b"hello", "b/end.c": b"hello\n"},
        ["같은 이름 / 다른 내용", "차이 1개"]
    )


def empty_duplicates():
    check_demo(
        {"apple.txt": b"", "zebra.txt": b""},
        ["다른 이름 / 같은 내용", "혼동 그룹: 1개"]
    )


def too_many_files():
    files = {f"file_{i:03d}.txt": b"" for i in range(201)}
    check_demo(files, ["현재 분석 한도는 200개"], success=False)


def menu_selection():
    with tempfile.TemporaryDirectory(prefix="fg-map-menu-") as directory:
        root = Path(directory)
        (root / "aa.c").write_text("int n = 1;\n")
        (root / "ab.c").write_text("int n = 2;\n")
        (root / "zzzz.txt").write_text("independent content\n")

        inputs = "\n".join([
            "6", str(root),
            "1", "3",
            "abc",
            "1", "1",
            "1", "2",
            "0", "0", ""
        ])

        result = subprocess.run(
            [str(PROGRAM)], input=inputs,
            capture_output=True, text=True, timeout=15
        )
        output = result.stdout + result.stderr

        assert result.returncode == 0, output
        for text in [
            "같은 혼동 그룹 안의 파일을 선택하세요.",
            "표시된 파일 번호를 입력하세요.",
            "서로 다른 파일을 선택하세요.",
            "비교 결과: 다른 내용"
        ]:
            assert text in output, output

        assert output.count("=== Filename Guard ===") == 2, output


def menu_eof():
    with tempfile.TemporaryDirectory(prefix="fg-map-eof-") as directory:
        root = Path(directory)
        (root / "aa.c").write_text("left\n")
        (root / "ab.c").write_text("right\n")

        result = subprocess.run(
            [str(PROGRAM)],
            input=f"6\n{root}\n",
            capture_output=True, text=True, timeout=15
        )

        assert result.returncode == 0, result.stdout + result.stderr
        assert "프로그램을 종료합니다." in result.stdout


tests = [
    ("빈 폴더", empty_folder),
    ("같은 이름과 같은 내용", same_name_same_content),
    ("같은 이름과 다른 내용", same_name_different_content),
    ("관련 없는 이름의 내용 중복", unrelated_names_same_content),
    ("크기만 같은 파일을 중복으로 판단하지 않음", same_size_different_content),
    ("간접 연결 그룹과 직접 연결 구분", indirect_group),
    ("마지막 줄바꿈 차이 구분", final_newline),
    ("빈 파일끼리 내용 중복 판별", empty_duplicates),
    ("200개 초과 시 분석 중단", too_many_files),
    ("잘못된 선택 처리와 비교 후 메뉴 복귀", menu_selection),
    ("입력 종료 시 정상 종료", menu_eof)
]

failed = 0
for name, test in tests:
    try:
        test()
        print(f"통과: {name}")
    except Exception as error:
        failed += 1
        print(f"실패: {name}\n{error}")

print(f"\n혼동 지도 검사: {len(tests) - failed}/{len(tests)} 통과")
raise SystemExit(1 if failed else 0)

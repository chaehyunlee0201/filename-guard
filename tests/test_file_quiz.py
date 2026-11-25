from pathlib import Path
import re
import subprocess
import tempfile

PROJECT = Path(__file__).resolve().parent.parent
PROGRAM = PROJECT / "build/file_quiz_demo"

PAIR = {
    "a.c": 'scanf("%d", &n); puts("alpha");\n',
    "b.c": 'scanf("%d", &n); puts("beta");\n',
    "c.c": 'puts("gamma");\n'
}


def run_case(files, answers, expected=(), absent=(), success=True):
    with tempfile.TemporaryDirectory(prefix="fg-quiz-test-") as directory:
        root = Path(directory)

        for name, content in files.items():
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            if isinstance(content, bytes):
                path.write_bytes(content)
            else:
                path.write_text(content)

        result = subprocess.run(
            [str(PROGRAM), str(root)],
            input=answers,
            capture_output=True,
            text=True,
            timeout=15
        )

        output = result.stdout + result.stderr
        assert (result.returncode == 0) == success, output

        for text in expected:
            assert text in output, output

        for text in absent:
            assert text not in output, output

        return output


def clue_filter():
    run_case(PAIR, "scanf\n0\n", ["단서에 맞는 후보: 2개"])


def clue_retry():
    run_case(
        PAIR, "not_present_anywhere\nscanf\n0\n",
        ["일치하는 파일이 없습니다.", "단서에 맞는 후보: 2개"]
    )


def yes_select():
    output = run_case(
        PAIR, "scanf\n1\n1\n1\n",
        ['문구가 있었나요? "alpha"', "남은 후보: 1개", "선택한 파일:"]
    )
    selected = output.split("선택한 파일:")[-1].strip()
    assert selected.endswith("/a.c"), output


def no_select():
    output = run_case(
        PAIR, "scanf\n2\n2\n1\n",
        ["남은 후보: 1개", "선택한 파일:"]
    )
    selected = output.split("선택한 파일:")[-1].strip()
    assert selected.endswith("/b.c"), output


def unknown_answer():
    output = run_case(
        PAIR, "scanf\n3\n0\n",
        ["질문 2 / 남은 후보 2개"]
    )
    assert output.count('문구가 있었나요? "alpha"') == 1, output


def undo_answer():
    output = run_case(
        PAIR, "scanf\n1\nb\n0\n",
        ["남은 후보: 1개"]
    )
    assert output.count("질문 1 / 남은 후보 2개") == 2, output


def restart_clue():
    run_case(
        PAIR, "scanf\n1\nr\ngamma\n0\n",
        ["단서에 맞는 후보: 2개", "단서에 맞는 후보: 1개"]
    )


def identical_contents():
    run_case(
        {"a.c": "puts(\"same\");\n", "b.c": "puts(\"same\");\n"},
        "\n0\n",
        ["남은 후보: 2개", "더 구별할 단서가 없습니다."],
        ["질문 1 /"]
    )


def ignore_comments():
    run_case(
        {
            "a.c": "// phantom_call()\nint n = 1;\n",
            "b.c": "/* hidden_call() */\nint n = 2;\n"
        },
        "\n0\n",
        ["남은 후보: 2개"],
        ["질문 1 /"]
    )


def balanced_question():
    files = {
        "a.c": "rare_call(); split_call();\n",
        "b.c": "rare_call(); split_call();\n",
        "c.c": "rare_call();\n",
        "d.c": "int n;\n"
    }
    output = run_case(files, "\n0\n")
    match = re.search(r"코드에 '([^']+)\(\.\.\.\)'", output)
    assert match and match.group(1) == "split_call", output


def text_file_question():
    run_case(
        {"a.txt": "apple juice\n", "b.txt": "orange juice\n"},
        "\n0\n",
        ['문구가 있었나요? "apple juice"']
    )


def invalid_input():
    run_case(
        PAIR, "scanf\nhello\n0\n",
        ["표시된 선택지를 입력하세요."]
    )


def empty_project():
    run_case({}, "", ["검색 대상 파일이 없습니다."])


def input_eof():
    run_case(PAIR, "", ["기억나는 함수·코드·문구"])


def oversized_file():
    run_case(
        {"large.txt": b"a" * 65537},
        "",
        ["내용을 읽을 수 없는 파일:"],
        success=False
    )


def nul_file():
    run_case(
        {"binary.txt": b"hello\x00world"},
        "",
        ["내용을 읽을 수 없는 파일:"],
        success=False
    )



def main_menu_flow():
    with tempfile.TemporaryDirectory(prefix="fg-quiz-main-") as directory:
        root = Path(directory)

        for name, content in PAIR.items():
            (root / name).write_text(content)

        result = subprocess.run(
            [str(PROJECT / "build/filename_guard")],
            input=f"7\n{root}\nscanf\n1\n1\n1\n0\n",
            capture_output=True,
            text=True,
            timeout=15
        )

        output = result.stdout + result.stderr
        assert result.returncode == 0, output
        assert "7. 파일 스무고개" in output, output
        assert f"선택한 파일: {root / 'a.c'}" in output, output
        assert output.count("=== Filename Guard ===") == 2, output
        assert "프로그램을 종료합니다." in output, output


tests = [
    ("메인 메뉴에서 파일 선택 후 복귀", main_menu_flow),
    ("기억 단서로 후보 필터링", clue_filter),
    ("일치하는 단서가 없으면 재입력", clue_retry),
    ("예 답변 후 미리 보기와 파일 선택", yes_select),
    ("아니요 답변 후 파일 선택", no_select),
    ("모름은 후보를 유지하고 질문을 변경", unknown_answer),
    ("이전 답변 되돌리기", undo_answer),
    ("기억 단서 재입력", restart_clue),
    ("내용이 같으면 여러 후보 유지", identical_contents),
    ("주석의 함수 형태를 질문에서 제외", ignore_comments),
    ("후보를 균등하게 나누는 질문 우선", balanced_question),
    ("텍스트 파일 문장으로 질문 생성", text_file_question),
    ("잘못된 선택 입력 처리", invalid_input),
    ("빈 프로젝트 처리", empty_project),
    ("입력 종료 처리", input_eof),
    ("파일 크기 제한", oversized_file),
    ("NUL 바이트 파일 거절", nul_file)
]

failed = 0

for name, test in tests:
    try:
        test()
        print(f"통과: {name}")
    except Exception as error:
        failed += 1
        print(f"실패: {name}\n{error}")

print(f"\n파일 스무고개 검사: {len(tests) - failed}/{len(tests)} 통과")
raise SystemExit(1 if failed else 0)

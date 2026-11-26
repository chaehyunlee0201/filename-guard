from pathlib import Path
import subprocess
import tempfile

PROJECT = Path(__file__).resolve().parent.parent

DRIVER = r'''
#include "visualization.h"
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "tree") == 0)
        return visualization_print_tree(argv[2], stdout) == -1 ? 1 : 0;

    if (argc < 2 || strcmp(argv[1], "relations") != 0 || (argc - 2) % 2)
        return 2;

    size_t count = (size_t)(argc - 2) / 2;
    FileRelation *items = count ? calloc(count, sizeof(*items)) : NULL;
    if (count && items == NULL)
        return 2;

    for (size_t i = 0; i < count; i++) {
        items[i].source = argv[2 + i * 2];
        items[i].target = argv[3 + i * 2];
    }

    RelationList list = {
        .items = items, .count = count, .capacity = count
    };

    int result = visualization_print_relations(&list, stdout);
    free(items);
    return result == -1 ? 1 : 0;
}
'''


def run(program, *arguments, success=True):
    result = subprocess.run(
        [str(program), *map(str, arguments)],
        capture_output=True, text=True, timeout=10
    )
    output = result.stdout + result.stderr
    assert (result.returncode == 0) == success, output
    return output


def test_indent(program, root):
    for name in ("left", "right"):
        (root / name).mkdir()
        (root / name / "leaf.c").write_text("hello\n")
    output = run(program, "tree", root)
    assert "│   └── leaf.c" in output, output


def test_links(program, root):
    (root / ".git").mkdir()
    (root / ".git/secret.c").write_text("hidden\n")
    (root / "back").symlink_to(root, target_is_directory=True)
    output = run(program, "tree", root)
    assert "back" in output and "secret.c" not in output, output
    assert output.count("back") == 1, output


def test_missing(program, root):
    a, b, c = [root / name for name in ("a.c", "b.c", "c.c")]
    a.touch()
    c.touch()
    output = run(program, "relations", a, b, b, c)
    assert f"{b} [삭제됨]" in output, output
    assert str(c) in output, output


def test_cycle(program, root):
    a, b = root / "a.c", root / "b.c"
    output = run(program, "relations", a, b, b, a)
    assert str(a) in output and str(b) in output, output
    assert "[순환 관계]" in output, output


def test_mixed(program, root):
    a, b, x, y = [
        root / name for name in ("a.c", "b.c", "x.c", "y.c")
    ]
    output = run(program, "relations", a, b, x, y, y, x)
    for path in (a, b, x, y):
        assert str(path) in output, output
    assert "[순환 관계]" in output, output


def test_shared(program, root):
    a, b, c, d = [
        root / name for name in ("a.c", "b.c", "c.c", "d.c")
    ]
    output = run(program, "relations", a, c, b, c, c, d)
    assert output.count(str(c)) == 2, output
    assert output.count(str(d)) == 1, output
    assert "[후속 관계는 앞서 표시]" in output, output


def test_no_relations(program, root):
    output = run(program, "relations")
    assert "저장된 파일 관계가 없습니다." in output, output


def test_empty_tree(program, root):
    output = run(program, "tree", root)
    assert str(root) in output and "── " not in output, output


def test_missing_tree(program, root):
    run(program, "tree", root / "missing", success=False)


tests = [
    ("하위 폴더의 UTF-8 들여쓰기", test_indent),
    (".git 제외와 심볼릭 링크 순환 방지", test_links),
    ("삭제된 중간 파일 표시와 후속 관계 유지", test_missing),
    ("시작 파일 없는 순환 관계 표시", test_cycle),
    ("일반 관계와 별도 순환 관계 모두 표시", test_mixed),
    ("여러 원본과 공유 후속 관계 표시", test_shared),
    ("빈 관계 목록", test_no_relations),
    ("빈 폴더 구조", test_empty_tree),
    ("없는 폴더 오류 처리", test_missing_tree)
]

with tempfile.TemporaryDirectory(prefix="fg-visual-test-") as directory:
    work = Path(directory)
    driver = work / "driver.c"
    program = work / "visual_test"
    driver.write_text(DRIVER)

    subprocess.run([
        "gcc", "-std=c11", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
        "-I" + str(PROJECT / "include"), str(driver),
        str(PROJECT / "src/visualization.c"),
        str(PROJECT / "src/visualization_relations.c"),
        "-o", str(program)
    ], check=True)

    failed = 0

    for index, (name, test) in enumerate(tests):
        root = work / f"case-{index}"
        root.mkdir()

        try:
            test(program, root)
            print(f"통과: {name}")
        except Exception as error:
            failed += 1
            print(f"실패: {name}\n{error}")

    print(f"\n시각화 검사: {len(tests) - failed}/{len(tests)} 통과")
    raise SystemExit(1 if failed else 0)

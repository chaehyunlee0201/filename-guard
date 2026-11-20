from pathlib import Path
import subprocess
import tempfile

program = Path("build/filename_guard").resolve()
passed = 0
total = 0

def setup(base, name):
    root = base / name
    (root / "lab").mkdir(parents=True)
    (root / "submit").mkdir()
    (root / "lab/end.c").write_bytes(b"int n = 3;\n")
    (root / "lab/end_final.c").write_bytes(b"int n = 4;\n")
    return root

def run(root, name, answers):
    return subprocess.run(
        [str(program), str(root), str(root / "submit"), name],
        input=answers,
        capture_output=True,
        text=True,
        timeout=10
    )

def check(name, condition, result):
    global passed, total
    total += 1
    passed += int(condition)
    print(f"{'통과' if condition else '실패'}: {name}")
    if not condition:
        print(result.stdout)
        print(result.stderr)
        print("종료 코드:", result.returncode)

with tempfile.TemporaryDirectory(prefix="filename-guard-check-") as directory:
    base = Path(directory)

    root = setup(base, "empty")
    result = run(root, "new.txt", "2\n1\n")
    target = root / "submit/new.txt"
    check(
        "빈 파일 실제 생성",
        result.returncode == 0
        and target.is_file()
        and target.stat().st_size == 0,
        result
    )

    root = setup(base, "cancel")
    result = run(root, "cancel.c", "0\n")
    check(
        "취소하면 파일과 기록 폴더를 생성하지 않음",
        result.returncode == 0
        and not (root / "submit/cancel.c").exists()
        and not (root / ".filename_guard").exists(),
        result
    )

    root = setup(base, "collision")
    target = root / "submit/end.c"
    target.write_bytes(b"keep this content\n")
    result = run(root, "end.c", "2\n0\n")
    check(
        "기존 경로에서 생성 요청을 차단하고 내용 보존",
        result.returncode == 0
        and target.read_bytes() == b"keep this content\n",
        result
    )

    root = setup(base, "without_record")
    result = run(root, "end.c", "3\n1\n1\n0\n")
    target = root / "submit/end.c"
    check(
        "관계 등록 없이 복사만 수행",
        result.returncode == 0
        and target.is_file()
        and target.read_bytes() == (root / "lab/end.c").read_bytes()
        and not (root / ".filename_guard").exists(),
        result
    )

    root = setup(base, "record_failure")
    storage = root / ".filename_guard"
    storage.write_bytes(b"existing item\n")
    result = run(root, "end.c", "3\n1\n1\n1\n")
    target = root / "submit/end.c"
    check(
        "관계 저장 실패를 구분하고 성공한 복사본은 유지",
        result.returncode == 2
        and target.is_file()
        and target.read_bytes() == (root / "lab/end.c").read_bytes()
        and storage.read_bytes() == b"existing item\n",
        result
    )

print(f"\n연결 검사: {passed}/{total} 통과")
raise SystemExit(0 if passed == total else 1)

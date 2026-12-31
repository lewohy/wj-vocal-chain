#!/usr/bin/env python3
"""MR이 섞인 음원에서 보컬을 분리한 뒤 refvox-analyze로 프로필 JSON을 만듦.

분석 알고리즘은 플러그인과 같은 C++ 도구가 맡고, 이 스크립트는 분리 모델만 연결함.
플러그인에서는 만들어진 .json을 '레퍼런스 불러오기'로 열면 됨.

예:
  python separate_and_analyze.py song.mp3 --analyzer ./refvox-analyze -o song.json
  python separate_and_analyze.py song.wav --analyzer ./refvox-analyze -o song.json \\
      --separator "my-onnx-separator --input {input} --output {output}"
"""

from __future__ import annotations

import argparse
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path


def separate_with_demucs(source: Path, folder: Path) -> Path:
    """Demucs(htdemucs)로 보컬 스템을 만듦. 처음 실행할 때 모델을 내려받음."""
    subprocess.run(
        [sys.executable, "-m", "demucs", "--two-stems", "vocals", "-o", str(folder), "--", str(source)],
        check=True,
    )
    stems = list(folder.rglob("vocals.wav"))
    if len(stems) != 1:
        raise RuntimeError(f"보컬 스템을 찾지 못함: {folder}")
    return stems[0]


def separate_with_command(template: str, source: Path, folder: Path) -> Path:
    """임의의 분리 프로그램을 실행함. {input}과 {output}은 파일 경로로 바뀜."""
    if "{input}" not in template or "{output}" not in template:
        raise ValueError("--separator에는 {input}과 {output}이 모두 있어야 함")
    stem = folder / "vocals.wav"
    # 틀을 먼저 나눈 뒤 경로를 끼워 넣어, 경로의 공백이나 따옴표가 명령으로 해석되지 않게 함.
    command = [part.replace("{input}", str(source)).replace("{output}", str(stem)) for part in shlex.split(template)]
    subprocess.run(command, check=True)
    if not stem.is_file():
        raise RuntimeError("분리 프로그램이 출력 파일을 만들지 않음")
    return stem


def main() -> int:
    parser = argparse.ArgumentParser(description="보컬 분리 후 RefVox 프로필 생성")
    parser.add_argument("source", type=Path, help="MR이 섞인 음원")
    parser.add_argument("--analyzer", type=Path, required=True, help="refvox-analyze 실행 파일")
    parser.add_argument("-o", "--output", type=Path, required=True, help="만들 프로필 JSON")
    parser.add_argument("--separator", help="Demucs 대신 쓸 명령. {input}과 {output}을 포함해야 함")
    options = parser.parse_args()

    source = options.source.resolve()
    if not source.is_file():
        parser.error(f"파일이 없음: {source}")

    try:
        with tempfile.TemporaryDirectory(prefix="refvox-") as name:
            folder = Path(name)
            if options.separator:
                stem = separate_with_command(options.separator, source, folder)
            else:
                stem = separate_with_demucs(source, folder)
            subprocess.run(
                [str(options.analyzer.resolve()), str(stem), "--external", "--name", source.name, "-o", str(options.output.resolve())],
                check=True,
            )
    except (subprocess.CalledProcessError, OSError, RuntimeError, ValueError) as error:
        print(f"실패: {error}", file=sys.stderr)
        return 1

    print(f"저장함: {options.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 1 ]]; then
  echo "usage: $0 <source.c|source.cpp> [program-args...]" >&2
  exit 2
fi

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SRC="$1"
shift

if [[ ! -f "$SRC" ]]; then
  echo "source file not found: $SRC" >&2
  exit 2
fi

mkdir -p "$ROOT_DIR/build/profiler"

base="$(basename "$SRC")"
name="${base%.*}"
exe="$ROOT_DIR/build/profiler/$name"

case "$SRC" in
  *.c)
    compiler="${CC:-gcc}"
    "$compiler" -std=c11 -g -O0 -fno-inline -fno-omit-frame-pointer "$SRC" -o "$exe"
    ;;
  *.cc|*.cpp|*.cxx)
    compiler="${CXX:-g++}"
    "$compiler" -std=c++17 -g -O0 -fno-inline -fno-omit-frame-pointer "$SRC" -o "$exe"
    ;;
  *)
    echo "unsupported source extension: $SRC" >&2
    exit 2
    ;;
esac

bash "$ROOT_DIR/scripts/profile_executable.sh" "$exe" "$@"

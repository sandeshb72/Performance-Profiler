#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 1 ]]; then
  echo "usage: $0 <executable> [program-args...]" >&2
  exit 2
fi

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PIN_ROOT="${PIN_ROOT:-}"
TRACE_LIMIT="${TRACE_LIMIT:-200000}"
OUT_DIR="${OUT_DIR:-"$ROOT_DIR/output"}"
PROGRAM="$1"
shift

if [[ -z "$PIN_ROOT" ]]; then
  echo "PIN_ROOT is not set. Example: PIN_ROOT=/opt/pin $0 ./a.out" >&2
  exit 2
fi

if [[ ! -e "$PROGRAM" ]]; then
  echo "program not found: $PROGRAM" >&2
  exit 2
fi

case "$(uname -s)" in
  CYGWIN*|MINGW*|MSYS*)
    PIN_BIN="$PIN_ROOT/pin.exe"
    TOOL_EXT=".dll"
    ;;
  *)
    PIN_BIN="$PIN_ROOT/pin"
    TOOL_EXT=".so"
    ;;
esac

if [[ ! -x "$PIN_BIN" && ! -f "$PIN_BIN" ]]; then
  echo "pin launcher not found at $PIN_BIN" >&2
  exit 2
fi

mkdir -p "$OUT_DIR"

make -C "$ROOT_DIR/pin_tool" "PIN_ROOT=$PIN_ROOT" "obj-intel64/perf_profiler$TOOL_EXT"

TOOL="$ROOT_DIR/pin_tool/obj-intel64/perf_profiler$TOOL_EXT"

"$PIN_BIN" \
  -t "$TOOL" \
  -o "$OUT_DIR/flat_profile.txt" \
  -csv "$OUT_DIR/function_profile.csv" \
  -trace "$OUT_DIR/bb_func_trace.csv" \
  -trace_limit "$TRACE_LIMIT" \
  -- "$PROGRAM" "$@"

echo "Wrote:"
echo "  $OUT_DIR/flat_profile.txt"
echo "  $OUT_DIR/function_profile.csv"
echo "  $OUT_DIR/bb_func_trace.csv"


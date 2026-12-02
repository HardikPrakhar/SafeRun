#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/build/saferun"

cd "$ROOT"

cmake -S . -B build
cmake --build build

check_output() {
    local expected="$1"
    shift
    local output
    output="$("$@" 2>&1 || true)"
    if ! grep -Fq "$expected" <<<"$output"; then
        echo "FAILED: expected '$expected'"
        echo "$output"
        exit 1
    fi
    echo "PASS: $expected"
}

check_output "Verdict      : Accepted" "$BIN" submit examples/sum.cpp tests 1000 2
check_output "Verdict      : Wrong Answer" "$BIN" submit examples/wrong_answer.cpp tests 1000
check_output "Verdict      : Time Limit Exceeded" "$BIN" submit examples/infinite_loop.cpp tests 150
check_output "Verdict      : Runtime Error" "$BIN" submit examples/runtime_error.cpp tests 1000
check_output "Verdict      : Output Limit Exceeded" "$BIN" submit examples/large_output.cpp tests 2000
check_output "Verdict      : Accepted" "$BIN" submit examples/empty_input.cpp tests/empty 1000
check_output "Verdict      : Time Limit Exceeded" "$BIN" submit examples/child_process.cpp tests 250

if "$BIN" submit examples/compile_error.cpp tests 1000 > /tmp/saferun-compile-error.log 2>&1; then
    echo "FAILED: invalid C++ should fail compilation"
    exit 1
fi
grep -Fq "Compilation Error" /tmp/saferun-compile-error.log
echo "PASS: Compilation Error"

if "$BIN" submit examples/does_not_exist.cpp tests 1000 > /tmp/saferun-missing.log 2>&1; then
    echo "FAILED: missing source should fail"
    exit 1
fi
grep -Fq "Compilation Error" /tmp/saferun-missing.log
echo "PASS: missing source"

check_output "Recent submissions:" "$BIN" history

echo
echo "All SafeRun integration checks passed."

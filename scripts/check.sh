#!/bin/sh
# Static analysis and style checks. Run from anywhere:
#     scripts/check.sh [build-dir]
# The build directory (default: build) must have been configured with meson, so that
# compile_commands.json exists. Exits with a non-zero status if a check fails.

set -u
root=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-$root/build}
status=0

cd "$root" || exit 1

echo "== clang-format (style from .clang-format)"
if command -v clang-format >/dev/null 2>&1; then
    # shellcheck disable=SC2046
    clang-format --dry-run --Werror $(find src examples -name '*.cpp' -o -name '*.h') || status=1
else
    echo "clang-format not installed, skipped"
fi

echo "== cppcheck"
if command -v cppcheck >/dev/null 2>&1; then
    cppcheck --enable=warning,performance,portability --inconclusive --std=c++17 --error-exitcode=1 \
        --suppress=missingIncludeSystem --suppress=unusedFunction --suppress=uninitMemberVar:src/ui/SNI.cpp \
        -DWITH_AMD -DWITH_SNI -DWITH_LIBSASS -DUSE_LOGFILE -DGBAR_DATADIR='"/usr/share"' \
        -I src/core -I src/system -I src/ui --quiet src/gBar.cpp src/*/*.cpp || status=1
else
    echo "cppcheck not installed, skipped"
fi

echo "== clang-tidy (checks from .clang-tidy)"
if command -v clang-tidy >/dev/null 2>&1 && [ -f "$build/compile_commands.json" ]; then
    # shellcheck disable=SC2046
    clang-tidy -p "$build" --quiet --warnings-as-errors='*' $(find src -name '*.cpp') 2>/dev/null | grep -E 'warning|error' && status=1
else
    echo "clang-tidy or $build/compile_commands.json missing, skipped"
fi

echo "== shellcheck"
if command -v shellcheck >/dev/null 2>&1; then
    shellcheck scripts/*.sh || status=1
else
    echo "shellcheck not installed, skipped"
fi

exit $status

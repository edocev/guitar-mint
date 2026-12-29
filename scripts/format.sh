#!/bin/sh
# format.sh          rewrite our C++ files
# format.sh --check  only report
cd "$(dirname "$0")/.." || exit 1
mode=-i
[ "$1" = --check ] && mode="--dry-run --Werror"
find src tests tools -name '*.h' -o -name '*.cpp' | xargs .venv/bin/clang-format $mode

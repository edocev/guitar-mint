#!/bin/sh
# clang-tidy over our sources, using the debug preset's build description.
cd "$(dirname "$0")/.." || exit 1
[ -f build/debug/compile_commands.json ] || { echo "Run: cmake --preset debug"; exit 1; }
find src -name '*.cpp' | xargs -P "$(nproc)" -n 1 .venv/bin/clang-tidy -p build/debug --quiet

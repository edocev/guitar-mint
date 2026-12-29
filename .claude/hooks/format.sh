#!/bin/sh
# After Claude edits a C++ file in this project, format it. Reads the tool call as JSON on stdin.
file=$(python3 -c 'import json,sys; print(json.load(sys.stdin).get("tool_input", {}).get("file_path", ""))')
case "$file" in
  "$CLAUDE_PROJECT_DIR"/src/*.h | "$CLAUDE_PROJECT_DIR"/src/*.cpp | "$CLAUDE_PROJECT_DIR"/tests/*.h | \
  "$CLAUDE_PROJECT_DIR"/tests/*.cpp | "$CLAUDE_PROJECT_DIR"/tools/*.h | "$CLAUDE_PROJECT_DIR"/tools/*.cpp)
    "$CLAUDE_PROJECT_DIR/.venv/bin/clang-format" -i "$file" ;;
esac

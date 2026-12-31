#!/bin/sh
# One-time setup: pinned format/lint tools in .venv, and the pre-commit checks.
set -e
cd "$(dirname "$0")/.."
python3 -m venv .venv
.venv/bin/pip install -q --require-hashes --only-binary :all: -r requirements-dev.txt
git config core.hooksPath .githooks
echo "Ready. Next: cmake --preset debug && cmake --build --preset debug && ctest --preset debug"

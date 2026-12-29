#!/usr/bin/env python3
"""Fails if a layer includes something above it, or if dsp/engine include JUCE."""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent / "src"
ALLOWED = {"dsp": {"dsp"}, "engine": {"engine", "dsp"}, "app": {"app", "engine", "dsp"},
           "ui": {"ui", "app", "engine", "dsp"}}
JUCE_FREE = {"dsp", "engine"}


def problems(layer, text):
    for number, line in enumerate(text.splitlines(), 1):
        match = re.match(r'\s*#\s*include\s*[<"]([^>"]+)', line)
        if not match:
            continue
        target = match.group(1)
        top = target.split("/")[0]
        if target.startswith("."):
            yield number, f"use a path from src/, not {target}"
        elif top in ALLOWED and top not in ALLOWED[layer]:
            yield number, f"{layer} must not include {target}"
        elif layer in JUCE_FREE and "juce" in target.lower():
            yield number, f"{layer} must stay free of JUCE ({target})"


def main():
    # Prove the checker can fail before trusting that it passes.
    assert list(problems("dsp", "#include <juce_core/juce_core.h>")) and list(problems("engine", '#include "ui/X.h"'))
    found = [f"{path.relative_to(ROOT.parent)}:{number}: {message}"
             for layer in ALLOWED for path in sorted((ROOT / layer).rglob("*")) if path.suffix in {".h", ".cpp"}
             for number, message in problems(layer, path.read_text())]
    print("\n".join(found) or "Layers OK")
    return bool(found)


sys.exit(main())

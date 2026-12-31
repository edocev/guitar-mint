#!/usr/bin/env python3
"""Fails if files that git would publish contain personal data or secrets."""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PATTERNS = {
    "home folder path": r"/(?:home|Users)/[A-Za-z][\w.-]*/",
    "email address": r"\b[\w.+-]+@(?!(?:users\.noreply\.github|anthropic|example)\.com\b)[\w-]+(?:\.[\w-]+)*\.[a-z]{2,}\b",
    "private key": r"-----BEGIN [A-Z ]*PRIVATE KEY-----",
    "access token": r"\b(?:gh[pousr]_\w{30,}|github_pat_\w{30,}|sk-[\w-]{20,}|AKIA[0-9A-Z]{16})",
    "audio device serial": r"MiniFuse_\d_\d{6,}",
}
SKIP = {"LICENSE"}
PICTURES = {".png"}  # compressed, so any match in them is chance


def scan(text):
    return [name for name, pattern in PATTERNS.items() if re.search(pattern, text)]


def main():
    # Built from pieces so this file does not trip its own check.
    assert scan("/ho" + "me/someone/x") and scan("someone" + "@" + "mail.org") and scan("gh" + "p_" + "a" * 36)
    listed = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "-z"], cwd=ROOT, check=True,
                            stdout=subprocess.PIPE).stdout.decode().split("\0")
    found = []
    for name in filter(None, listed):
        path = ROOT / name
        if name in SKIP or path.suffix in PICTURES or not path.is_file():
            continue
        for number, line in enumerate(path.read_text(errors="ignore").splitlines(), 1):
            found += [f"{name}:{number}: {kind}" for kind in scan(line)]
    print("\n".join(found) or "No private data found")
    return bool(found)


sys.exit(main())

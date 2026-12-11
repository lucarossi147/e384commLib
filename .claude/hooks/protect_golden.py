#!/usr/bin/env python3
"""PreToolUse hook: block any change to the golden test files.

The goldens are the oracle for the refactor; only Luca may change them.
Exit code 2 blocks the tool call and shows stderr to Claude.
"""
import json
import re
import sys

PROTECTED = re.compile(r"(^|[/\s'\"=])tests/golden(/|\b)")
# Shell constructs that write or delete files.
WRITES = re.compile(r"(>|\btee\b|\bsed\s+-i|\brm\b|\bmv\b|\bcp\b|\btruncate\b|\bgit\s+(checkout|restore|rm)\b)")


def blocked(event: dict) -> bool:
    tool = event.get("tool_name", "")
    args = event.get("tool_input", {}) or {}
    if tool in ("Edit", "Write", "MultiEdit", "NotebookEdit"):
        return bool(PROTECTED.search(args.get("file_path", "") or args.get("notebook_path", "")))
    if tool == "Bash":
        command = args.get("command", "")
        regenerates = "E384COMMLIB_UPDATE_GOLDEN" in command
        return regenerates or bool(PROTECTED.search(command) and WRITES.search(command))
    return False


def main() -> int:
    event = json.load(sys.stdin)
    if blocked(event):
        print(
            "tests/golden/ is the oracle and is read-only for agents. "
            "If a golden looks wrong, stop and explain the diff to Luca "
            "(or propose an entry for tests/golden/ALLOWED_DIFFS.md in your message).",
            file=sys.stderr,
        )
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())

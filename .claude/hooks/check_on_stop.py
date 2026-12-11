#!/usr/bin/env python3
"""Stop hook: do not let a session end with a red build or failing tests.

Runs scripts/check when there are uncommitted changes under src/, tests/ or devicedb/.
Exit code 2 sends the failure back to Claude so it keeps working.
`stop_hook_active` prevents an endless loop: the second stop is always allowed.
"""
import json
import os
import subprocess
import sys

WATCHED = ("src/", "tests/", "devicedb/", "include/", "CMakeLists.txt")


def dirty(root: str) -> bool:
    status = subprocess.run(
        ["git", "status", "--porcelain"], cwd=root, capture_output=True, text=True
    ).stdout.splitlines()
    return any(line[3:].startswith(WATCHED) for line in status)


def main() -> int:
    event = json.load(sys.stdin)
    root = os.environ.get("CLAUDE_PROJECT_DIR", os.getcwd())
    check = os.path.join(root, "scripts", "check")
    if event.get("stop_hook_active") or not os.path.exists(check) or not dirty(root):
        return 0
    result = subprocess.run([check], cwd=root, capture_output=True, text=True)
    if result.returncode == 0:
        return 0
    tail = "\n".join((result.stdout + result.stderr).splitlines()[-40:])
    print(f"scripts/check failed; fix it or explain why before stopping:\n{tail}", file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())

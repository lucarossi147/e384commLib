# Where the refactor stands (read this first)

**Goal:** device data moves out of the C++ constructors into a SQLite DB, with no behaviour change.

**Status, 2026-12-14:** no device data has moved yet. So far the branch contains only the safety net that
proves a move changed nothing, plus 4 bug fixes you approved.

## What is in the branch

| Part | Size | Written by hand? | What it is for |
|------|------|------------------|----------------|
| `tests/` harness code | ~2 400 lines | yes | Builds every device on Linux and records what it does |
| `tests/golden/` | ~740 000 lines | **no, generated** | The recorded reference output. Never read it, only diff it |
| `tests/generated/`, `tests/stubs/` | ~600 lines | generated / copied | List of devices and factory tables; fake vendor SDKs |
| Library changes (`src/`, `include/`) | ~330 lines | yes | D1, D3, D9 fixes; test access (`friend`) |
| Docs and tooling | ~900 lines | yes | Plan, decisions, quirks, agent rules |

Only the first and fourth rows are code to review. The goldens are like a screenshot: the computer compares them.

## How the safety net works

```
for each of the 92 devices:
    build the device object (no hardware: fake SDKs)
    snapshot   -> every setting the constructor made          -> compare with tests/golden/snapshot/<Device>.txt
    for each of 24 scenarios (ranges, protocols, ...):
        call the public API
        record the command words it would send               -> compare with tests/golden/trace/<Device>/<scenario>.txt
```

If a refactor step changes any byte a device would send, a test fails and prints the first differing line.

Run it: `scripts/check` (about 1 minute, 2302 tests).

The files worth reading, in this order:
1. `tests/scenarios.cpp`: the list of what is exercised (each scenario is one function).
2. `tests/test_command_traces.cpp`: how one recording is compared (100 lines).
3. `tests/deviceinspector.cpp`: what the snapshot lists.

## What is left to an MVP

MVP = **one kind of device data (e.g. the current/voltage ranges) is read from the DB for all 92 devices**, the
constructors no longer contain it, and the tests are green. Steps:

1. Schema for that one kind of data, reviewed by you (small: a few tables).
2. A loader in C++ (DB rows -> the existing range structures).
3. Move the data device by device, deleting the constructor code; tests prove nothing changed.

Everything else (coders, protocols, factory, the remaining plan phases) comes after the MVP, one kind of data at a time.

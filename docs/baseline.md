# Baseline before the refactor (Phase 0.4, 2026-12-11)

Measured on `development` (cbac39a) plus the Phase 0 harness, Linux, GCC 13, Debug.

## Size of the code to shrink

| What                                   | Lines  |
|----------------------------------------|--------|
| `src/devices/*.cpp` + `*.h`            | 67 490 |
| `src/messagedispatcher.cpp` + header   |  8 272 |

## Test suite

- 1 381 tests: 92 construction snapshots, 1 factory-table test, 1 288 command traces (92 devices x 14).
- `scripts/check` runs everything in about 40 s (two cores).

## Line coverage of the library by the suite (gcovr)

| Area                          | Coverage |
|-------------------------------|----------|
| `src/` (all)                  | 83 %     |
| `src/devices/`                | 88.5 %   |
| `src/messagedispatcher.cpp`   | 44 %     |
| `src/commandcoder.cpp`        | 77 %     |

To reproduce:

    cmake -S tests -B build-coverage -GNinja -DE384COMMLIB_COVERAGE=ON && cmake --build build-coverage
    build-coverage/e384commlib_tests --gtest_brief=1
    gcovr -r . --filter src/ --print-summary build-coverage

## Known gaps (to close before the units that need them)

- The RX path is not exercised: frame parsing uses `rxWordOffsets`, `rxWordLengths`, `rxSyncWord`, packet sizes.
  Those move to the DB in "communication and packet params", so that unit first needs RX traces
  (synthetic frames in, decoded data out).
- Transport framing (Opal Kelly registers, FTDI and UDB packets) is not traced; the traces stop at the TX queue.
- Calibration loading, liquid junction and offset recalibration (behaviour, not data) are mostly uncovered.
- The coverage build changes how the undefined behaviour of 4 devices plays out (see `docs/quirks.md`):
  their traces fail in the coverage build. Open question for Luca.

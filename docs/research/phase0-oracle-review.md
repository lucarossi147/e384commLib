# Phase 0 oracle review (test-skeptic, 2026-12-11)

Mutation check on a scratch copy of the original C++ (repository untouched):

| # | Mutation (realistic refactor slip)                                   | File                                                  | Caught? |
|---|----------------------------------------------------------------------|-------------------------------------------------------|---------|
| M1 | `digitalOutputsNum = 4` changed to `3`                              | `src/devices/emcr384patchclamp_el07e_fw_v05.cpp:108`  | no      |
| M2 | `fanTrimmerWMax` 5900 changed to 5950 rpm                           | `src/devices/emcr192blm_el03c_mb03_mez04_fw_v01.h:114`| no      |
| M3 | `protocolFrequencyRange.min` set to 0 (mixed up with positive range)| `src/devices/emcr4x10mhz.cpp:65`                      | no      |
| control | `protocolItemsWordsNum` 16 changed to 17                       | `src/devices/emcr8patchclamp_el07cd_artix7.cpp:91`    | yes (15 failures) |

Conclusion: data that ends up in a coder is well protected; data that stays outside coders (members not in
the snapshot, device-subclass members, values only used for validation or the GUI) is not.

Gaps, most dangerous first:

1. The factory test compares the scraped table with itself; it never calls `getDeviceType`. Real logic to pin:
   fake id first, tuple before id map, first tuple wins, fwMinor/fwPatch ignored. Goldens are keyed by class
   name, which breaks if classes are deleted (PLAN 3.2).
2. Grouped DACs: 24x devices have `stimulusBlockSize = 8` and per-group coders; the `{3,4}` selection crosses a
   group only on 32x, and all multi-channel calls repeat one value, so last-writer semantics are never seen.
3. Clipped values are stored and re-encoded on range switches, but invalid calls run isolated, so that state
   is discarded.
4. `digitalOutputsNum` (only EL07e fw_v05 has 4) is not in the snapshot; the corpus only uses outputs {0,2}.
5. Protocol frequency ranges: not in the snapshot; the corpus only uses f0 = max with step 0.
6. Fans and temperature control: trimmer constants and PID defaults are subclass members; only one fan speed
   (below the minimum) is probed; `setTemperatureControl(Pid)` never called.
7. Compensations: CC Cfast never encoded (CC modality never selected first), global enables never called,
   values never set while a type is enabled, only default ranges.
8. State arrays: `stateMaxNum`, `stateWordOffset`, `stateWordsNum` not in the snapshot; only 3 states used.
9. Custom flag/option/double defaults and descriptions (GUI data, e.g. network defaults on 24x fwv05) are
   invisible: add a "features" scenario recording every getter.
10. Reconnect: a second bring-up is never traced.
11. `applyFlag = false` batching is never used.
12. Sampling is only swept in the default modality (the CC map applies in CC/ZCC) and not per clock divider on EL08b.

Concrete scenarios for each gap are in PLAN.md 0.5b.

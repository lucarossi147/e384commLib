# Decisions by Luca

Answers to questions raised during the refactor. Agents follow these; changing one needs Luca.

## 2026-12-14: Phase 0 findings (see docs/quirks.md)

| # | Topic | Decision |
|---|-------|----------|
| D1 | Heap overflow on `Emcr2x10MHz_FET_SB_PCBV01_V01` and `EmcrQc01aTB_PCBV02` (one default VC current range for per-channel ranges) | **Fix now**: size the defaults per channel. The new traces are approved differences; the devices are compared strictly again. |
| D2 | `EmcrQc01aTB_V01` and `EmcrQc01aTB_ExtVcm_V01` abort in the `ranges` scenario, cause unknown | **Exclude for now**: their traces are written but not compared, until the cause is found and Luca decides. |
| D3 | Missing bounds checks (`enableCompensation` channel past the end, `setCompValues` above the range, `setStateArrayEnabled` past the last channel) | **Fix**: return `ErrorValueOutOfRange` instead of crashing. Approved differences. |
| D4 | Members never initialised (`defaultRsCorrBwIdx` on 64 devices; `protocolWordOffset`, `protocolItemsWordsNum` on `EmcrFtdiLibLoadTestFake`, `EmcrSuperDuck_PCBV01`) | **Nullable in the DB**, keep the "unset" behaviour. |
| D5 | 8 classes no factory creates | **Delete in Phase 3** cleanup once no factory device depends on them; not modelled in the DB. |
| D6 | Dead coders (created, then replaced by a derived class; only in `coders`) | **Drop** them; the snapshot difference is approved. |
| D7 | The 12 test gaps from the oracle review | **Close all 12 in Phase 0** before any data moves. |
| D8 | Where intentional fixes go | **Separate commits on the refactor branch**, one per fix, each with its `tests/golden/ALLOWED_DIFFS.md` entry. |

How approved differences are applied: the fix commit changes the code, regenerates only the affected goldens,
and adds an entry to `tests/golden/ALLOWED_DIFFS.md` naming the decision (D1, D3, D6), the devices and files.
The `reviewer` checks that the golden diff contains nothing beyond what the entry describes.

## 2026-12-14: after applying D1 and D3

| # | Topic | Decision |
|---|-------|----------|
| D2 (revised) | `EmcrQc01aTB_V01`, `EmcrQc01aTB_ExtVcm_V01` | Root cause found (all-channels `setVCCurrentRange`, see D9): **compare them normally**, no exclusion list. |
| D3a | D3 changing error codes of calls that already failed | **Keep the old error codes**: the index check runs after the existing checks; only former crashes change. |
| D3b | `Emcr4PatchClamp_EL07c_artix7_PCBV00_1/2_fw_v01` (4 channels on the 8-channel constructor): compensation calls on channels 4-7 used to send commands | **Accepted**: they are rejected with `ErrorValueOutOfRange`. |
| D9 | All-channels `setVCCurrentRange(idx)` passed one index for N channels (read past the end with independent ranges) | **Approved fix** (132e5fb): one index per channel. |
| D10 | Regenerating goldens | Claude regenerates and commits them; Luca reviews. Each regeneration states which tests changed and why, and approved differences go into `tests/golden/ALLOWED_DIFFS.md`. |

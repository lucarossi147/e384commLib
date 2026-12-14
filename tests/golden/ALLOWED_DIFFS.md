# Approved differences from the original code

Every place where the goldens deliberately differ from what the original e384commLib produced.
Each entry names the decision (docs/decisions.md), the commit, and exactly which goldens it changes.
The `reviewer` checks that a golden diff contains nothing beyond its entry.

The baseline is commit "Goldens for the extended oracle, recorded on the original library code".

## D1 + D9: per-channel VC current ranges no longer overflow (1c14d9b, 132e5fb)

- Snapshots `Emcr2x10MHz_FET_SB_PCBV01_V01`, `EmcrQc01aTB_PCBV02`: `defaultVcCurrentRangeIdxs` has one entry per
  channel (2 and 4), each the device's declared default.
- Traces of `Emcr2x10MHz_FET_SB_PCBV01_V01` (all 24): bring-up completes; every scenario runs instead of
  `<aborted>`.
- Traces of `EmcrQc01aTB_PCBV02` (11), `EmcrQc01aTB_V01` (4), `EmcrQc01aTB_ExtVcm_V01` (4): the all-channels
  `setVCCurrentRange` sets every channel; the words written for range index entries past the first, and the
  scenarios that used to abort, change accordingly.

## D3: index checks instead of crashes (536f9bc, ebd00ed, be3de59)

- `compensations` traces of the 28 patch-clamp and test-board devices: `enableCompensation` and `setCompValues`
  with a channel past the end return `0x00040003` (ErrorValueOutOfRange) instead of `<aborted>`
  (52 lines per device). Calls that already failed for another reason keep their error code (D3a).
- `compensations` traces of `Emcr4PatchClamp_EL07c_artix7_PCBV00_1_fw_v01` and `_PCBV00_2_fw_v01`: the calls on
  channel 4 (and by the same check 5-7; coders exist, the device has 4 channels) now return `0x00040003` and send
  nothing (D3b). **Open, waiting for Luca:** this includes 20 `setCompValues({4}, type 4/6/7/8/10, ...)` calls per
  device that used to return `0x00050000` (not implemented) without sending anything, which D3a would keep.
- `state_arrays` traces of `Emcr4x10MHzFake`, `Emcr4x10MHz_PCBV01_V03`, `Emcr4x10MHz_PCBV03_V04`,
  `EmcrOkLibLoadTestFake`: `setStateArrayEnabled(past the end)` returns `0x00040003` instead of `<aborted>`.

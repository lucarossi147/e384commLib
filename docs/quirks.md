# Device quirks

Irregularities that must be preserved (or consciously fixed with Luca's approval).
For each: devices affected, where in the C++, how the DB models it, which test covers it.

See also the short list in `CLAUDE.md`. Add new entries at the bottom.

## Found while building the Phase 0 oracle (2026-12-11)

The traces record these as they are. Each one is a decision for Luca: keep (bit-exact) or fix (an entry in
`tests/golden/ALLOWED_DIFFS.md`).

### Undefined behaviour in the original code

- **Per-channel VC current range indices sized from the defaults.** `Emcr2x10MHz_FET_SB_PCBV01_V01` and
  `EmcrQc01aTB_PCBV02` set `independentVcCurrentRanges = true` but size `defaultVcCurrentRangeIdxs` to 1.
  `initializeMemory` copies the defaults into `selectedVcCurrentRangeIdx`, so `setVCCurrentRange` writes past
  the end for every channel but 0 (`messagedispatcher.cpp`, per-channel branch). The FET device crashes during
  bring-up (`deviceConfiguration` -> `setClampingModality` -> `setVCCurrentRange`); the QC01a PCBV02 bring-up throws
  `bad_alloc` from the corrupted heap. On Windows this is the same heap overflow, just with other symptoms.
  Traces: every scenario of the FET device ends in `<aborted>` at bring-up; `EmcrQc01aTB_PCBV02/connect`.
- **`EmcrQc01aTB_V01` and `EmcrQc01aTB_ExtVcm_V01` abort in the `ranges` scenario.** Cause found 2026-12-14:
  the all-channels `setVCCurrentRange(idx, apply)` passes a 1-entry index vector together with every channel
  index; with independent per-channel ranges the loop reads `currentRangeIdx[idx]` past its end. Same cause
  for the crashes left on the FET SB and QC01a PCBV02 devices after D1. Proposed fix in commit 132e5fb.
- **No bounds checks** (calls with invalid input, recorded as `[isolated] ... <aborted>`):
  `enableCompensation` with a channel index past the end (224 cases), `setCompValues` with a channel index past
  the end (1144 cases: crash or `bad_array_new_length`), `setStateArrayEnabled` past the last channel.
  Fixed by D3 (536f9bc).
- **Value vectors are never checked against the channel list** in the 3-argument overloads (`setVCCurrentRange`,
  `setCCVoltageRange`, `enableCompensation`, `setCompValues`): a shorter value vector reads past its end.
  `setCCVoltageRange` also picks per-channel coders from `independentVcCurrentRanges`, the VC-current flag.
  Not fixed (not part of D3): to decide.
- **4-channel devices built on the 8-channel constructor**: `Emcr4PatchClamp_EL07c_artix7_PCBV00_1_fw_v01` and
  `_PCBV00_2_fw_v01` keep coders for 8 channels and set `currentChannelsNum = 4`. Before D3, compensation calls on
  channels 4-7 encoded and sent commands; now they return `ErrorValueOutOfRange`. To confirm.
- The traces run every case in a fresh process with address randomization off, so these outcomes are the same
  on every run. Only "aborted" is recorded, not the signal or exception, which depend on the memory layout.

### Members a constructor never sets

Recorded as `<uninitialized>` in the snapshots: `defaultRsCorrBwIdx` on 64 devices;
`protocolWordOffset` and `protocolItemsWordsNum` on `EmcrFtdiLibLoadTestFake` and `EmcrSuperDuck_PCBV01`.

### API contracts that are easy to get wrong

- `getCompFeatures` writes one range per channel into the caller's vector and never resizes it: the caller must
  size it to the channel count, or it writes out of bounds.

### Other

- `emcr10mhzsb.h` reused the include guard of `emcr10mhz.h` (fixed in Phase 0, no behaviour change).
- 8 device classes are never created by a factory: `Emcr2x10MHz_PCBV01_V01`, `Emcr2x10MHz_PCBV02_V01`,
  `Emcr384PatchClamp_EL07c_prot_v06_fw_v01`, `Emcr384PatchClamp_EL07d_prot_v06_fw_v01`,
  `Emcr384PatchClamp_EL07d_prot_v06_fw_v02`, `Emcr384PatchClamp_EL07d_prot_v07_fw_v03`, `Emcr4x10MHz_PCBV01_V02`,
  `Emcr4x10MHz_PCBV03_V03` (some are only base classes of factory devices). They have no snapshot or trace.
- Some constructors create coders that no member points to any more (listed as `coders.unnamed[i]` in the
  snapshots, e.g. 2100 on the 192 BLM fw_v06 family). To classify in Phase 1.1.
- `Emcr192Blm_EL03c_Mb03_Mez05_fw_v07` presets command word 9 to `0x0A` in its constructor: preset words are part of
  the device description (snapshot `txStatus.word[...]`).

## Found while closing the oracle gaps (2026-12-14)

- `setStateArrayState(i, ...)` does not check `i` against `stateMaxNum` (crash at 31 on the 4x10MHz devices and
  the Opal Kelly load-test fake; recorded isolated).
- `getVoltageProtocolRangeFeature(i)` and `getCurrentProtocolRangeFeature(i)` do not check `i` (crash past the
  last range). The `features` scenario only asks valid indexes.
- Mutation check repeated on the new scenarios: digital output count (snapshot), fan trimmer maximum
  (fans_and_temperature, features) and protocol frequency minimum on a factory device (snapshot,
  protocol_details) are now all caught. The first frequency mutation had hit `Emcr4x10MHz_PCBV01_V02`, a
  class no factory creates (D5), which is why nothing could catch it.

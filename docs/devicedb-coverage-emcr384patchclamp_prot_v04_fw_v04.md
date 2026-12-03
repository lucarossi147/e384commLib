# Coverage: Emcr384PatchClamp_prot_v04_fw_v04

What the constructor of `src/devices/emcr384patchclamp_prot_v04_fw_v04.cpp`
(1,555 lines) defines, and how much of it the database holds.

Legend: **✓** modeled · **~** modeled with a caveat · **✗** not modeled · **n/a** the class does not define it

## Summary

| Area | Items | ✓ | ~ | ✗ |
|---|---:|---:|---:|---:|
| Identity and layout | 3 | 3 | | |
| Clamping modalities | 2 | 1 | | 1 |
| Signal ranges and defaults | 8 | 8 | | |
| Filters and defaults | 8 | 8 | | |
| Sampling and ADC maps | 6 | 6 | | |
| Parameter ranges (compensation, calibration, protocol time) | 18 | 17 | 1 | |
| Coder families | 70 | 60 | 10 | |
| Protocol settings | 4 | | 1 | 3 |
| Communication settings | 9 | | | 9 |
| Compensation configuration | 5 | | 1 | 4 |
| **Total** | **133** | **103** | **13** | **17** |

Every one of the 22,915 coder objects the constructor creates has its exact
word and bit in the database (21,379 addressable elements plus 1,536
MultiCoders). The test replays the constructor's loops and checks each one.
All ranges are bit-exact with the C++ values.

Behavior is out of scope for the data: `initializeHW`, the `turn*On`
methods, compensation enabling, the user↔ASIC transforms and the
compensable bounds. They become the behavior family in the Rust core.

## Detail

### Identity and layout
| Item | Status | Where |
|---|---|---|
| `deviceName` = "384PatchClamp" | ✓ | `device_definition.name` |
| `totalBoardsNum` = 24 | ✓ | `device_definition.boards` |
| `currentChannelsNum` = `voltageChannelsNum` = 384 | ✓ | `channels_per_board` = 16, total generated. Assumes current = voltage, with per-modality override available |
| VCM | n/a | not set by this class: `vcm` is NULL |
| Detection tuple | n/a | no tuple in `deviceTupleMapping` maps to this class (see findings) |

### Clamping modalities
| Item | Status | Where |
|---|---|---|
| `clampingModalitiesArray` {VC, CC}, default VC | ✓ | `device_clamping_modality` (display order, default) |
| `availableVoltageSourcesIdxs`, `availableCurrentSourcesIdxs` (VC → 0, CC → 1) | ✗ | candidate: two columns on `device_clamping_modality` |

### Signal ranges and filters
All four range arrays (VC voltage, VC current ×4, CC current, CC voltage),
the four filter arrays (3 + 8 + 3 + 8 filters) and their eight default
indexes are modeled. They're attached to the VC and CC configurations as
stimulus and readout sets.

### Sampling
Sampling rates (5), default, integration steps, `sr2srm` (all sampling mode
0), `sr2LpfVcCurrentMap` and `sr2LpfCcVoltageMap`: all ✓.

### Parameter ranges
| Item | Status |
|---|---|
| `pipetteCapacitanceRange` (4), `membraneCapValueRange` (4), `membraneCapTauValueRange` (2), `rsCorrValueRange`, `rsPredGainRange`, `rsPredTauRange` | ✓ formulas kept as SQL expressions |
| `rRShuntConductanceCalibRange` (one per VC current range) | ✓ computed from the VC current and voltage ranges |
| `calibVcVoltageGainRange`, `calibCcCurrentGainRange`, `calibVcCurrentGainRange`, `calibCcVoltageGainRange` | ✓ |
| `calib*OffsetRanges` (copies of the signal ranges) | ✓ by reference: the offset coders point at the signal range sets |
| `protocolTimeRange`, `positiveProtocolTimeRange` | ✓ |
| `liquidJunctionRangesArray` | ~ ranges ✓, but `defaultLiquidJunctionRangeIdx` has no place: parameter sets have no default |

Which modality exposes which parameter (`device_modality_parameter`) is my
inference from `enableVcCompensations` / `enableCcCompensations`: liquid
junction and all compensations in VC, Cfast in CC.

### Coders
All 70 families fit the address model (word, bit, axes with linear strides),
including the multi coders, whose selector and value bits interleave in
8-bit slots.

~ **Protocol coders (10 families)**: rest ×2 and stim0/stim0Step/stim1/stim1Step ×2.
Their resolution is the range step, but their bounds are the full 16-bit
scale (`-res*32768`, `+res*65535`), not the range bounds. The schema can
only take parameters from a range set as-is or as literals, so they're
stored as literals. A clone that changes the VC voltage range would leave
them stale.

### Protocol settings
| Item | Status |
|---|---|
| `protocolMaxItemsNum` 15, `protocolWordOffset` 204, `protocolItemsWordsNum` 16 | ~ implicit in the protocol coders' addresses and axes, not stored as values |
| `voltage/currentProtocol{Step,Ramp,Sin}Implemented` (6 flags) | ✗ |
| `protocolFpgaClockFrequencyHz` | ✗ only its result (the time range step) is stored |
| default hold and half tuners (0 V, 0 A) | ✗ |

### Communication settings (all ✗; already on the "next candidates" list)
`fwSize_B` (6,313,296), `motherboardBootTime_s` (formula),
`waitingTimeBeforeReadingData` (2 s), `rxSyncWord` (0x5aa5),
`packetsPerFrame` (1), the RX message layout (data load, header 4, tail 1,
status 1), `rxMaxWords` / `maxInputDataLoadSize`,
`txDataWords` (4888) / `txMaxWords` / `txMaxRegs`, and the initial TX
status (word 2 = 0x0070, fans on).

### Compensation configuration
| Item | Status |
|---|---|
| `availableCompensationsControls` {U_CpVc, U_Cm, U_Rs, U_RsCp, U_RsPg, U_CpCc} | ~ approximated by `device_modality_parameter`; user-domain controls are not the same as ASIC parameters |
| `rsCorrBwArray` (8 bandwidths, divided by `clockRatio`), default, option strings | ✗ an option list, not a range |
| `defaultUserDomainParams` | ✗ derived from the ranges |
| `nominalClock` 102.4, `actualClock` 81.92 | ✗ only used inside formulas |
| `membraneCapValueInjCapacitance` {5, 15, 45, 135} | ✗ used by `computeAsicCmCinj` at runtime: belongs to the behavior family's constants |

## Findings

1. **This device can't be detected.** No `(family, subversion, fw)` tuple in
   `deviceTupleMapping` resolves to `Device384PatchClamp_prot_v04_fw_v04`,
   and it isn't in the serial-number map either. The same is true for its
   siblings `prot_v04_fw_v03`, `prot_v04_fw_v05` and `prot_v05_fw_v06`. It can
   only be built by calling the factory with its `DeviceTypes_t` directly.
   The closest reachable device is `Emcr384PatchClamp_EL07e_fw_v05`.
2. **VC and CC coders share registers on purpose.** 14 coder pairs write the
   same bits (holding and half tuners, calibration gains and offsets,
   protocol rest and stim, Cfast enable and value). The modality decides which
   one is written. `check_coder_overlap` reports exactly these pairs. The
   coder model needs an "active in modality" attribute so the check can
   ignore pairs that are never active together.
3. **Coder parameters need a third mode**: "resolution from a range set,
   bounds from the bit width" (the protocol coders).
4. **Parameter range sets need a default** (liquid junction).
5. **Channel sources are per-modality data** and fit on `device_clamping_modality`.
6. **VCM is optional.** This class doesn't define it, so `vcm` is now nullable.
7. **Bug, same as in the EL07e classes:** `setCompValues`, case `U_CpCc`
   (line 1846), encodes `A_Cp` but stores the result in `asicParams[A_RsPtau]`.

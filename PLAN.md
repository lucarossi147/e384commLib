# Plan: device data out of code, into SQLite

Work top to bottom. Tick a box only when its tests are green and it is committed.
Rules and context are in `CLAUDE.md`; the running log is `PROGRESS.md`.

Human gates (stop and wait for Luca): **G1** after Phase 1 (schema approval),
**G2** at the end (hardware test). Everything else runs unattended.

## Phase 0: the oracle (nothing is refactored before this is done)

The original C++ is the reference. Every later step must reproduce its output exactly.

- [x] 0.1 Test harness builds **every** device class on Linux with no vendor SDKs.
      Reuse `tests/stubs/*` and `tests/deviceinspector.*` from branch `device-db`
      (`git show origin/device-db:<path>`). Fake transport that records every outgoing
      message instead of sending it.
- [x] 0.2 **Construction snapshot** per device: every member the constructor sets
      (identity, layout, ranges, filters, sampling rates, protocol params, compensation
      config) and every coder's layout and scale, one fact per line, fixed order.
      Files: `tests/golden/snapshot/<Class>.txt`.
- [x] 0.3 **Command traces** per device: run the scenario corpus below through the public
      API and record the exact command words sent (word index, value, trigger, order).
      Files: `tests/golden/trace/<Class>/<scenario>.txt`. Deterministic, no wall clock.
- [x] 0.4 `scripts/check` (configure + build + ctest, short failure output) and a
      coverage report (`gcovr`). Record baseline coverage and baseline LOC of `src/devices`.
- [ ] 0.5 Commit the goldens. Create an empty `tests/golden/ALLOWED_DIFFS.md`.
      Ask the `test-skeptic` agent whether the corpus can miss a regression; extend it.

- [ ] 0.5b Close the gaps found by the test-skeptic review (docs/research/phase0-oracle-review.md). Mutation test:
      3 realistic slips in data outside coders went undetected (digital outputs count, fan trimmer constant,
      protocol frequency range); a coder-layout slip was caught. In order:
      - [x] factory: call the real getDeviceType (OK, FTDI, UDB) with stubbed device info for every tuple, id
            fallback, unknown tuple; key goldens by device type, not class name (classes may be deleted in 3.2)
      - [x] snapshot: add the missing members (protocol frequency ranges, digitalOutputsNum, state array sizes,
            custom defaults/descriptions, gateVoltageRange, calibrationFileRequired, ...) and device-subclass data
            (fan trimmer, PID defaults)
      - [x] "features" scenario: every get*Features / getCustom* result after connect and after each switch
      - [x] grouped DACs (24x block 8, 32x): distinct values per channel in a group, last-writer, re-encode on range switch
      - [x] clipping kept in-process (WarningValueClipped then range switch); isolate only calls known to crash
      - [x] digital outputs {0..4,15}; sine frequency min/max/steps; state array at stateMaxNum
      - [x] fans and temperature control (speeds around the Fast/Slow threshold, PID, synthetic temperatures)
      - [x] compensations with global enables, per VC range pair, CC Cfast in current clamp
      - [x] reconnect (second bring-up identical), applyFlag=false batching, sampling in CC and per clock divider
- [x] 0.6 Decisions on the Phase 0 findings taken by Luca: see `docs/decisions.md` (D1-D8).
- [ ] 0.6a Apply D2: list the two QC01a devices in `tests/golden/undefined_behaviour.txt`, not compared.
- [x] 0.6b Apply D1: per-channel default VC current ranges on the FET and QC01a PCBV02 devices (own commit + ALLOWED_DIFFS).
- [x] 0.6c Apply D3: bounds checks returning `ErrorValueOutOfRange` (one commit per function + ALLOWED_DIFFS).
- [ ] 0.6d **Luca**: approve the proposed setVCCurrentRange fix (132e5fb), which also removes the cause behind D2.
- [ ] 0.6e **Luca**: approve regenerating the goldens (new tests + approved differences), then ALLOWED_DIFFS.md.
- [ ] 0.7 RX traces (synthetic frames in, decoded data out) before the "communication and packet params" units.
- [ ] 0.8 Transport framing traces (Opal Kelly registers, FTDI and UDB packets), same reason.

### Scenario corpus (per device, skip what the device does not implement)

Expected-error results are part of the trace too.

- connect + `initializeHW` sequence as sent.
- Every range setter (VC/CC current, VC/CC voltage), every index, plus one out of range.
- Every filter and sampling-rate setting, every index.
- Holding voltage/current, tuners, offsets: min, max, zero, one step, out of range,
  on the first channel, the last channel, all channels, and **across a channel-group boundary**
  (e.g. channels 3 and 4 on the 32-channel device with groups of 4).
- Protocols, for each VC voltage range and each CC current range:
  structure (`protId`, items, sweeps, rest); one item of **each implemented type**
  (step, ramp, sine) at item 0 and at the last item slot; a loop (next < current,
  reps > 1); apply-steps on and off; stim-half on; digital outputs set;
  `startProtocol` twice (with and without a new structure); `stopProtocol`.
- State arrays (structure, one state of each kind, start), where implemented.
- Compensations: enable/disable each kind, set each value at min/max, per channel.
- Zap, ASIC reset, debug bits, any other public setter the device implements.
- Each clamping modality switch, in every allowed order pair.

## Phase 1: schema design  (ends at gate G1)

- [ ] 1.1 **Inventory**: a script that lists, for every device class, every data member
      and coder it sets, with its values. Output `docs/inventory.md` (generated, not
      hand-written): what is identical across devices, what varies, what is a one-off.
- [ ] 1.2 **Prior art**: run the `schema-researcher` agent on register/field description
      formats (CMSIS-SVD, SystemRDL, IP-XACT, PeakRDL, svd2rust) and on protocol/sequence
      modelling. Output `docs/research/schema-prior-art.md`.
- [ ] 1.3 **Draft schema**: `devicedb/schema.sql` (STRICT, FKs, no inheritance, `draft`
      flag, stride arrays, scales that refer to ranges, explicit quirk columns),
      expansion views, and `docs/schema.md` with an ER diagram (Mermaid) and the
      10 queries the GUI and the library need, each with its SQL.
- [ ] 1.4 Model **four very different devices completely** in the draft DB, including
      their protocol layouts: one 384 patch clamp, one 10MHz, one 192 BLM, and the
      32-channel device with grouped DACs. Show that their snapshots can be rebuilt from
      the DB alone (a test, not a claim).
- [ ] 1.5 `scripts/dump-db` and the reverse load, round-trip tested
      (load, dump, load, dump gives identical files).
- [ ] **G1: STOP.** Summarise the schema, the open questions and the quirks found for Luca.
      Do not start Phase 2 until he approves.

## Phase 2: migration (unattended, one unit per commit or a few small commits)

A unit = one data category for one device family. Order: categories top to bottom,
and within each category families left to right. Expand or split units if a family
turns out not to be uniform (note it in `PROGRESS.md`).

Families: 384pc = 384patchclamp + 384voltageclamp + 16patchclamp, 384np = 384nanopores,
192blm, 8blm, 10m = 10mhz/2x/4x/sb/fet/festim, 24x = 24x10mhz, 32x = 32x10mhz,
8pc = 8patchclamp + 8npatchclamp, tb = testboards (el05c5, el07ab, el07cd), qc = qc01atb,
other = superduck and anything left (fakes and lib-load test devices last).

| Category                                           | 384pc | 384np | 192blm | 8blm | 10m | 24x | 32x | 8pc | tb | qc | other |
|----------------------------------------------------|-------|-------|--------|------|-----|-----|-----|-----|----|----|-------|
| identity, factory lookup (class by device id)      | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| layout: boards, channels, channel groups           | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| communication and packet params                    | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| ranges (VC/CC current/voltage), units              | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| filters, sampling rates, clock dividers, ADC map   | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| clamping modalities, stimulus/readout configs      | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| per-channel control coders                         | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| holding / tuner / offset coders                    | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| protocol header + item record layout               | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| state arrays                                       | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| compensations (config, ranges, coders)             | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| calibration defaults                               | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| default state and init values                      | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |
| remaining misc coders (zap, reset, debug, LEDs...) | [ ]   | [ ]   | [ ]    | [ ]  | [ ] | [ ] | [ ] | [ ] | [ ]| [ ]| [ ]   |

Behaviour that stays in code is named in the DB (e.g. `protocol_start = 'reset_flush_release'`),
implemented once in `messagedispatcher.cpp`, and covered by trace tests.

## Phase 3: cleanup

- [ ] 3.1 Remove dead per-device enums, `xxxNum` members redundant with `.size()`,
      duplicated loops; the factory switch becomes a DB lookup.
- [ ] 3.2 Device classes that became empty are deleted (the DB row + a behaviour name
      replaces them). Classes that remain hold only behaviour; each is listed in
      `docs/behaviour-catalogue.md` with why it cannot be data.
- [ ] 3.3 Final review: `reviewer` on the whole branch diff, `test-skeptic` on the tests.
      Report LOC before/after and coverage.

## Phase 4: hand-off  (gate G2)

- [ ] 4.1 Windows/MSVC build notes (not run here), the `.db` install step in CMake.
- [ ] 4.2 Hardware test list for Luca: which devices, which scenarios, what to look at.
- [ ] **G2: STOP.** Luca tests on hardware.

# Progress log

One line per event, newest at the bottom: `YYYY-MM-DD unit: what happened (commit)`.
Declined review nits go here with the reason.

- 2026-12-11 setup: agent kit added (CLAUDE.md, PLAN.md, .claude agents and hooks). Branch from `development` (cbac39a). Next: 0.1.
- 2026-12-11 0.1: harness builds all 92 factory devices on Linux with SDK stubs; fixed a clashing include guard in emcr10mhzsb.h (cd71f9c..08c59f1).
- 2026-12-11 0.2: construction snapshots + factory tables committed; unset members recorded as <uninitialized> (a781a81).
- 2026-12-11 0.3: 13 scenarios x 92 devices; each case in a fresh process, sleeps instant, ASLR off; findings in docs/quirks.md (74495f9).
- 2026-12-11 0.4: scripts/check (~40 s), coverage 83 % of src/, 44 % of messagedispatcher.cpp; docs/baseline.md (326cb3a).
- 2026-12-11 0.5: an attempt to skip trace comparison for the 4 devices with undefined behaviour was blocked (it is Luca's call, see 0.6); test-skeptic review running.
- 2026-12-11 0.5: goldens committed. test-skeptic review: 3 of 3 data mutations outside coders went undetected (a coder-layout mutation was caught); 12 gaps listed in docs/research/phase0-oracle-review.md and PLAN.md 0.5b. ALLOWED_DIFFS.md not created yet (waits for the 0.6 decision). Next: 0.5b.
- 2026-12-14 0.6: Luca decided D1-D8 (docs/decisions.md). Next: 0.5b (all 12 gaps), then 0.6a-c.
- 2026-12-14 0.5b: all 12 gaps closed in code (47a1e32, 5eb523d, cf18dab): real Opal Kelly detection on fake boards, 27 more snapshot members, 10 new scenarios. Repeated mutation check: all 3 caught. Goldens NOT regenerated: blocked pending Luca's approval.
- 2026-12-14 0.6b/c: D1 (1c14d9b) and D3 (536f9bc) applied. Found the root cause behind D2 (all-channels setVCCurrentRange reads past a 1-entry vector); fix proposed in 132e5fb, pending approval. With it the 4 devices run every scenario without aborting.
- 2026-12-14 review of D1/132e5fb/D3: D1 and 132e5fb confirmed. D3 fixed after review: the 26 copied guards became one helper, allChannelsExist, which accepts an empty list (allLessThan rejected it, a silent change for LabVIEW callers); the empty selection is now in the corpus. Open for Luca: D3 also changes error codes on calls that already failed (the index check now comes first) and rejects channels 4-7 on the two 4-channel devices built on the 8-channel constructor, which used to send commands.
- 2026-12-14 0.5/0.6: Luca approved D9 (range fix), D2 revised (compare the QC01a devices), D3a (keep old error codes, be3de59), D3b, D10 (Claude regenerates goldens, Luca reviews). Goldens recorded first on the original library code (b49de35, additions only except the UB device), then regenerated with the fixes: the diff matches tests/golden/ALLOWED_DIFFS.md exactly (36 devices + 2 snapshots). Suite: 2302 tests green. Next: 0.7 RX traces, 0.8 transport framing, then Phase 1.

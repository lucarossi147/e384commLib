"""Checks devices/emcr384patchclamp_prot_v04_fw_v04.sql against the C++ constructor.

The coder section replays the constructor's loops literally (the stateful
initialBit/initialWord updates with their wrap rules), so it tests that the
axis/stride model reproduces every address, not just a few samples.
"""
import sqlite3
from pathlib import Path

import pytest

HERE = Path(__file__).parent
DEVICEDB = HERE.parents[1] / "src" / "devicedb"
CHANNELS = 384
SHORT_MAX = 32767.0
INT13_MAX = 4095.0
LINT32_MAX = 2147483647.0
LINT32_MIN = -LINT32_MAX - 1.0
CLOCK_RATIO = 81.92 / 102.4
PROTOCOL_WORD_OFFSET = 204
PROTOCOL_ITEM_WORDS = 16
PROTOCOL_ITEMS = 15


@pytest.fixture(scope="module")
def db():
    conn = sqlite3.connect(":memory:")
    conn.executescript((DEVICEDB / "schema.sql").read_text())
    conn.executescript((DEVICEDB / "devices" / "emcr384patchclamp_prot_v04_fw_v04.sql").read_text())
    yield conn
    conn.close()


def rows(db, sql, *params):
    return db.execute(sql, params).fetchall()


# --- expected values, computed like the C++ ------------------------------------

def cpp_ranges():
    """Range set name -> [(min, max, step, prefix_exp)], as the constructor computes them."""
    def symmetric(top, divisor):
        return (-top, top, top / (divisor + 1.0))

    vc_voltage = [(-512.0, 511.875, 0.125, -3)]
    vc_current = [(*symmetric(top, SHORT_MAX), -9) for top in (10.0, 40.0, 40.0, 400.0)]
    cc_step = 8000.0 / (INT13_MAX + 1.0)
    cc_current = [(-8000.0, 8000.0 - cc_step, cc_step, -12)]
    cc_voltage = [(*symmetric(1000.0, SHORT_MAX), -3)]

    def pipette(c):
        step = 100.0e-3 / 64.0 / 80.0e-3 * c
        lo = 100.0e-3 / 80.0e-3 * c + step
        return (lo, lo + (64.0 - 1.0) * step, step, -12)

    def membrane(c):
        step = 2.0 / 64.0 * c
        lo = (1.0 + 2.0 / 64.0) * c
        return (lo, lo + (64.0 - 1.0) * step, step, -12)

    def tau(c):
        step = 51.2 / CLOCK_RATIO * c / 256.0
        return (step, step + (256.0 - 1.0) * step, step, -6)

    def rshunt(current_step):
        x = current_step / vc_voltage[0][2]
        return (-2.0 * x, 2.0 * x - x / 16384.0, x / 16384.0, -6)

    gain_step = 1.0 / 1024.0
    gain = [(0.0, SHORT_MAX * gain_step, gain_step, 0)]
    pred_gain_step = 1.0 / 16.0
    pred_tau_step = 2.0 / CLOCK_RATIO
    time_step = 1000.0 / 10.0e3

    return {
        "vcVoltageRangesArray": vc_voltage,
        "vcCurrentRangesArray": vc_current,
        "ccCurrentRangesArray": cc_current,
        "ccVoltageRangesArray": cc_voltage,
        "liquidJunctionRangesArray": vc_voltage,
        "pipetteCapacitanceRange": [pipette(c) for c in (2.5, 5.0, 10.0, 20.0)],
        "membraneCapValueRange": [membrane(c) for c in (5.0, 15.0, 45.0, 135.0)],
        "membraneCapTauValueRange": [tau(c) for c in (2.5, 25.0)],
        "rsCorrValueRange": [(0.4, 25.6, 0.4, 6)],
        "rsPredGainRange": [(1.0 + pred_gain_step, 1.0 + pred_gain_step + pred_gain_step * (64.0 - 1),
                             pred_gain_step, 0)],
        "rsPredTauRange": [(pred_tau_step, pred_tau_step + pred_tau_step * (256.0 - 1), pred_tau_step, -6)],
        "rRShuntConductanceCalibRange": [rshunt(r[2]) for r in vc_current],
        "calibVcVoltageGainRange": gain,
        "calibCcCurrentGainRange": gain,
        "calibVcCurrentGainRange": gain,
        "calibCcVoltageGainRange": gain,
        "protocolTimeRange": [(LINT32_MIN * time_step, LINT32_MAX * time_step, time_step, -3)],
        "positiveProtocolTimeRange": [(0.0, LINT32_MAX * time_step, time_step, -3)],
    }


class CoderReplay:
    """Records every coder the constructor creates: (role, element) -> (word, bit, bits)."""

    def __init__(self):
        self.elements = {}
        self.objects = 0

    def add(self, role, element, word, bit, bits):
        assert (role, element) not in self.elements
        self.elements[(role, element)] = (word, bit, bits)
        self.objects += 1

    def single(self, role, word, bit, bits):
        self.add(role, "", word, bit, bits)

    def packed(self, role, word, bit, bits=1, prefix=""):
        """The '++initialBit, wrap at CMC_BITS_PER_WORD' loop."""
        for ch in range(CHANNELS):
            self.add(role, f"{prefix}current_channel={ch}", word, bit, bits)
            bit += 1
            if bit == 16:
                bit, word = 0, word + 1

    def per_word(self, role, word, ranges=None):
        """One 16-bit word per channel; per-range coders restart from the same word."""
        for r in range(ranges or 1):
            w = word
            for ch in range(CHANNELS):
                prefix = f"range={r}," if ranges else ""
                self.add(role, f"{prefix}current_channel={ch}", w, 0, 16)
                w += 1

    def multi(self, role, sel_word, sel_bit, sel_bits, sel_step, sel_wrap, sel_restart,
              val_word, val_bit, val_bits, ranges):
        """A MultiCoder per channel: selector + one value coder per range + the multi itself."""
        for ch in range(CHANNELS):
            self.add(f"{role}.range", f"current_channel={ch}", sel_word, sel_bit, sel_bits)
            for r in range(ranges):
                self.add(f"{role}.value", f"current_channel={ch},range={r}", val_word, val_bit, val_bits)
            self.objects += 1                       # the MultiCoder object
            sel_bit += sel_step
            if sel_bit > sel_wrap:
                sel_bit, sel_word = sel_restart, sel_word + 1
            val_bit += 8
            if val_bit > 8:
                val_bit, val_word = 0, val_word + 1

    def stepped(self, role, word, bits, bit_step, wrap):
        """The 'initialBit += step; if (initialBit > wrap) { 0; word++ }' loop."""
        bit = 0
        for ch in range(CHANNELS):
            self.add(role, f"current_channel={ch}", word, bit, bits)
            bit += bit_step
            if bit > wrap:
                bit, word = 0, word + 1

    def protocol_items(self, role, word_offset, bit, bits, prefix=""):
        for item in range(PROTOCOL_ITEMS):
            self.add(role, f"{prefix}protocol_item={item}",
                     PROTOCOL_WORD_OFFSET + word_offset + PROTOCOL_ITEM_WORDS * item, bit, bits)


def cpp_coders():
    c = CoderReplay()
    c.single("asicResetCoder", 0, 0, 1)
    c.single("fpgaResetCoder", 0, 1, 1)
    c.single("samplingRateCoder", 0, 3, 4)
    c.single("clampingModeCoder", 0, 7, 2)
    c.single("sourceForVoltageChannelCoder", 3, 0, 4)
    c.single("sourceForCurrentChannelCoder", 3, 4, 4)
    for role, bit in (("vcCurrentRangeCoders", 0), ("vcVoltageRangeCoders", 4), ("ccCurrentRangeCoders", 8), ("ccVoltageRangeCoders", 12)):
        c.add(role, "item=0", 10, bit, 4)    # one-element vectors
    for role, bit in (("vcCurrentFilterCoder", 0), ("vcVoltageFilterCoder", 4), ("ccCurrentFilterCoder", 8), ("ccVoltageFilterCoder", 12)):
        c.single(role, 11, bit, 4)
    for role, word in (("liquidJunctionCompensationCoders", 12), ("enableStimulusCoders", 36), ("turnChannelsOnCoders", 60),
                       ("calSwCoders", 84), ("vcSwCoders", 108), ("ccSwCoders", 132), ("vcCcSelCoders", 156), ("ccStimEnCoders", 180)):
        c.packed(role, word, 0)
    c.single("protocolIdCoder", PROTOCOL_WORD_OFFSET, 0, 16)
    c.single("protocolItemsNumberCoder", PROTOCOL_WORD_OFFSET + 1, 0, 16)
    c.single("protocolSweepsNumberCoder", PROTOCOL_WORD_OFFSET + 2, 0, 16)
    c.add("voltageProtocolRestCoders", "item=0", PROTOCOL_WORD_OFFSET + 3, 0, 16)
    c.add("currentProtocolRestCoders", "item=0", PROTOCOL_WORD_OFFSET + 3, 0, 16)
    for kind in ("voltage", "current"):
        for name, offset in (("Stim0", 4), ("Stim0Step", 6), ("Stim1", 8), ("Stim1Step", 10)):
            c.protocol_items(f"{kind}Protocol{name}Coders", offset, 0, 32, prefix="item=0,")
    c.protocol_items("protocolTime0Coders", 12, 0, 32)
    c.protocol_items("protocolTime0StepCoders", 14, 0, 32)
    c.protocol_items("protocolItemIdxCoders", 16, 0, 16)
    c.protocol_items("protocolNextItemIdxCoders", 17, 0, 16)
    c.protocol_items("protocolLoopRepetitionsCoders", 18, 0, 16)
    c.protocol_items("protocolApplyStepsCoders", 19, 0, 1)
    c.protocol_items("protocolStimHalfCoders", 19, 1, 1)
    c.protocol_items("protocolItemTypeCoders", 19, 2, 4)
    for role, word in (("vHoldTunerCoders", 448), ("cHoldTunerCoders", 448), ("vHalfTunerCoders", 832), ("cHalfTunerCoders", 832),
                       ("liquidJunctionVoltageCoders", 4504)):
        c.per_word(role, word, ranges=1)
    c.per_word("calibRShuntConductanceCoders", 1216, ranges=4)
    c.per_word("calibVcVoltageGainCoders", 1600)
    c.per_word("calibVcVoltageOffsetCoders", 1984, ranges=1)
    c.per_word("calibCcCurrentGainCoders", 1600)
    c.per_word("calibCcCurrentOffsetCoders", 1984, ranges=1)
    c.per_word("calibVcCurrentGainCoders", 2368)
    c.per_word("calibVcCurrentOffsetCoders", 2752, ranges=4)
    c.per_word("calibCcVoltageGainCoders", 2368)
    c.per_word("calibCcVoltageOffsetCoders", 2752, ranges=1)
    c.packed("pipetteCapEnCompensationCoders", 3136, 0)
    c.multi("pipetteCapValCompensationMultiCoders", 3160, 6, 2, 8, 14, 6, 3160, 0, 6, ranges=4)
    c.packed("membraneCapEnCompensationCoders", 3352, 0)
    c.multi("membraneCapValCompensationMultiCoders", 3376, 6, 2, 8, 14, 6, 3376, 0, 6, ranges=4)
    # tau: 1 selector bit per channel, wrapping at 16 (the '== CMC_BITS_PER_WORD' rule)
    c.multi("membraneCapTauValCompensationMultiCoders", 3760, 0, 1, 1, 15, 0, 3568, 0, 8, ranges=2)
    c.packed("rsCorrEnCompensationCoders", 3784, 0)
    c.stepped("rsCorrValCompensationCoders", 3808, 6, 8, 8)
    c.stepped("rsCorrBwCompensationCoders", 4000, 3, 4, 12)
    c.packed("rsPredEnCompensationCoders", 4096, 0)
    c.stepped("rsPredGainCompensationCoders", 4120, 6, 8, 8)
    c.stepped("rsPredTauCompensationCoders", 4312, 8, 8, 8)
    c.packed("pipetteCapCcEnCompensationCoders", 3136, 0)
    c.multi("pipetteCapCcValCompensationMultiCoders", 3160, 6, 2, 8, 14, 6, 3160, 0, 6, ranges=4)
    return c


# --- definition, modalities, sampling --------------------------------------------

def test_foreign_key_check_is_clean(db):
    assert rows(db, "PRAGMA foreign_key_check") == []


def test_definition(db):
    assert rows(db, """SELECT name, transport_id, boards, channels_per_board, channels, vcm
                       FROM device_definition WHERE id = 1""") == [
        ("384PatchClamp", "opal_kelly", 24, 16, CHANNELS, None)]


def test_not_detectable(db):
    assert rows(db, "SELECT count(*) FROM device_identity") == [(0,)]


def test_modalities(db):
    assert rows(db, """SELECT modality_id, is_default, stimulus_ranges, stimulus_filters, readout_ranges, readout_filters
                       FROM v_device_modality ORDER BY display_order""") == [
        ("vc", 1, "vcVoltageRangesArray", "vcVoltageFiltersArray", "vcCurrentRangesArray", "vcCurrentFiltersArray"),
        ("cc", 0, "ccCurrentRangesArray", "ccCurrentFiltersArray", "ccVoltageRangesArray", "ccVoltageFiltersArray"),
    ]


def test_modality_defaults(db):
    # defaultVcCurrentRangeIdxs[0], defaultVcVoltageRangeIdx, defaultCc*RangeIdx, default*FilterIdx: all 0
    assert rows(db, """SELECT DISTINCT stimulus_default_range, stimulus_default_filter,
                              readout_default_range, readout_default_filter
                       FROM device_clamping_modality""") == [(0, 0, 0, 0)]


@pytest.mark.parametrize("name, expected", [
    ("vcVoltageFiltersArray", [1.0, 10.0, 35.0]),
    ("vcCurrentFiltersArray", [3.0, 3.6, 10.0, 12.0, 25.0, 30.0, 100.0, 120.0]),
    ("ccCurrentFiltersArray", [1.0, 10.0, 35.0]),
    ("ccVoltageFiltersArray", [3.0, 3.6, 10.0, 12.0, 25.0, 30.0, 100.0, 120.0]),
])
def test_filters(db, name, expected):
    assert rows(db, """SELECT f.value, f.prefix_exp FROM filter AS f JOIN filter_set AS s ON s.id = f.filter_set_id
                       WHERE s.name = ? ORDER BY f.idx""", name) == [(v, 3) for v in expected]


def test_sampling_rates(db):
    assert rows(db, """SELECT value, integration_step, sampling_mode, is_default FROM sampling_rate ORDER BY idx""") == [
        (5.0, 200.0, 0, 1), (10.0, 100.0, 0, 0), (20.0, 50.0, 0, 0), (40.0, 25.0, 0, 0), (80.0, 12.5, 0, 0)]


@pytest.mark.parametrize("filters", ["vcCurrentFiltersArray", "ccVoltageFiltersArray"])
def test_adc_filter_map(db, filters):
    # 5k -> 3.6k, 10k -> 10k, 20k -> 25k, 40k -> 30k, 80k -> 100k
    assert rows(db, """SELECT f.value FROM adc_filter_map AS m
                       JOIN filter_set AS s ON s.id = m.filter_set_id
                       JOIN filter AS f ON f.filter_set_id = m.filter_set_id AND f.idx = m.filter_idx
                       WHERE s.name = ? ORDER BY m.sampling_rate_idx""", filters) == [
        (3.6,), (10.0,), (25.0,), (30.0,), (100.0,)]


def test_modality_parameters(db):
    assert rows(db, "SELECT modality_id, parameter_id FROM device_modality_parameter ORDER BY 1, 2") == [
        ("cc", "pipette_capacitance"),
        ("vc", "liquid_junction"), ("vc", "membrane_capacitance"), ("vc", "membrane_tau"),
        ("vc", "pipette_capacitance"), ("vc", "rs_correction"), ("vc", "rs_prediction_gain"),
        ("vc", "rs_prediction_tau"),
    ]


# --- ranges: bit-exact -------------------------------------------------------------

@pytest.mark.parametrize("name, expected", sorted(cpp_ranges().items()))
def test_range_values_are_bit_exact(db, name, expected):
    actual = rows(db, """SELECT r.min_value, r.max_value, r.step, r.prefix_exp FROM range AS r
                         JOIN range_set AS s ON s.id = r.range_set_id WHERE s.name = ? ORDER BY r.idx""", name)
    assert actual == expected


def test_every_range_set_is_checked(db):
    assert {name for (name,) in rows(db, "SELECT name FROM range_set")} == set(cpp_ranges())


# --- coders ------------------------------------------------------------------------

@pytest.fixture(scope="module")
def replay():
    return cpp_coders()


def test_every_coder_element_matches_the_constructor(db, replay):
    actual = {(role, element): (word, bit, bits)
              for role, element, word, bit, bits in rows(db, "SELECT role_id, element, word, bit, bits_num FROM v_coder_element")}
    missing = replay.elements.keys() - actual.keys()
    extra = actual.keys() - replay.elements.keys()
    wrong = {k: (actual[k], replay.elements[k]) for k in actual.keys() & replay.elements.keys()
             if actual[k] != replay.elements[k]}
    assert (sorted(missing)[:5], sorted(extra)[:5], sorted(wrong.items())[:5]) == ([], [], [])


def test_coder_object_count_matches_the_constructor(db, replay):
    elements = rows(db, "SELECT count(*) FROM v_coder_element")[0][0]
    multis = rows(db, """SELECT count(*) FROM v_coder_element AS e
                         JOIN multi_coder AS m ON m.selector_coder_id = e.coder_id""")[0][0]
    assert elements + multis == replay.objects == 21379 + 4 * CHANNELS


def test_random_coder_maps(db):
    assert rows(db, """SELECT c.role_id, group_concat(m.to_value) FROM coder_map_item AS m
                       JOIN coder AS c ON c.id = m.coder_id GROUP BY c.role_id ORDER BY 1""") == [
        ("ccCurrentFilterCoder", "0,2,3"), ("vcVoltageFilterCoder", "0,2,3")]


def test_protocol_coder_literals(db):
    v = 0.125
    i = 8000.0 / (INT13_MAX + 1.0)
    expected = {(v, -v * 32768.0, -v * 32768.0 + v * 65535.0), (i, -i * 32768.0, -i * 32768.0 + i * 65535.0)}
    assert set(rows(db, "SELECT resolution, min_value, max_value FROM coder_double WHERE range_set_id IS NULL")) == expected


def test_multi_coder_thresholds(db):
    ranges = cpp_ranges()
    mean = lambda rs: [0.5 * (rs[k][1] + rs[k + 1][0]) for k in range(len(rs) - 1)]
    expected = {
        "pipetteCapValCompensationMultiCoders": mean(ranges["pipetteCapacitanceRange"]),
        "membraneCapValCompensationMultiCoders": mean(ranges["membraneCapValueRange"]),
        "membraneCapTauValCompensationMultiCoders": [ranges["membraneCapTauValueRange"][0][1] + ranges["membraneCapTauValueRange"][0][2]],
        "pipetteCapCcValCompensationMultiCoders": mean(ranges["pipetteCapacitanceRange"]),
    }
    actual = {}
    for role, threshold in rows(db, """SELECT c.role_id, t.threshold FROM multi_coder_threshold AS t
                                       JOIN coder AS c ON c.id = t.coder_id ORDER BY c.role_id, t.range_idx"""):
        actual.setdefault(role, []).append(threshold)
    assert actual == expected


CLEAN_CHECKS = ["check_index_gaps", "check_empty_set", "check_missing_default_modality",
                "check_missing_default_sampling_rate", "check_double_coder_params",
                "check_random_coder_map", "check_coder_axis_size", "check_multi_coder"]


@pytest.mark.parametrize("view", CLEAN_CHECKS)
def test_check_view_is_empty(db, view):
    assert rows(db, f"SELECT * FROM {view}") == []


def test_only_vc_cc_pairs_share_registers(db):
    """Known finding: VC and CC coders reuse the same registers on purpose (the
    modality picks which one is written). The overlap check flags exactly these
    pairs until the coder model can express 'active in modality'."""
    pairs = {roles for (roles,) in rows(db, "SELECT DISTINCT roles FROM check_coder_overlap")}
    assert pairs == {
        "calibCcVoltageOffsetCoders,calibVcCurrentOffsetCoders", "calibCcVoltageGainCoders,calibVcCurrentGainCoders",
        "calibCcCurrentOffsetCoders,calibVcVoltageOffsetCoders", "calibCcCurrentGainCoders,calibVcVoltageGainCoders",
        "cHoldTunerCoders,vHoldTunerCoders", "cHalfTunerCoders,vHalfTunerCoders",
        "pipetteCapCcValCompensationMultiCoders.value,pipetteCapValCompensationMultiCoders.value",
        "pipetteCapCcValCompensationMultiCoders.range,pipetteCapValCompensationMultiCoders.range",
        "pipetteCapCcEnCompensationCoders,pipetteCapEnCompensationCoders",
        "currentProtocolRestCoders,voltageProtocolRestCoders",
        "currentProtocolStim0Coders,voltageProtocolStim0Coders",
        "currentProtocolStim0StepCoders,voltageProtocolStim0StepCoders",
        "currentProtocolStim1Coders,voltageProtocolStim1Coders",
        "currentProtocolStim1StepCoders,voltageProtocolStim1StepCoders",
    }

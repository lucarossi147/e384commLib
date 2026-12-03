"""Tests for the device DB schema: constraints, views and check views.

Run with: python -m pytest test_schema.py
"""
import sqlite3
from pathlib import Path

import pytest

HERE = Path(__file__).parent
DEVICEDB = HERE.parents[1] / "src" / "devicedb"
CHECK_VIEWS = [
    "check_index_gaps",
    "check_empty_set",
    "check_missing_default_modality",
    "check_missing_default_sampling_rate",
    "check_double_coder_params",
    "check_random_coder_map",
    "check_coder_axis_size",
    "check_multi_coder",
    "check_coder_overlap",
]


@pytest.fixture
def db():
    conn = sqlite3.connect(":memory:")
    conn.executescript((DEVICEDB / "schema.sql").read_text())
    conn.executescript((HERE / "example.sql").read_text())
    yield conn
    conn.close()


def rows(db, sql, *params):
    return db.execute(sql, params).fetchall()


def violations(db, view):
    return rows(db, f"SELECT * FROM {view}")


def rejects(db, sql, *params):
    with pytest.raises(sqlite3.IntegrityError):
        db.execute(sql, params)


# --- the fixture is consistent ------------------------------------------------

def test_foreign_keys_enabled(db):
    assert rows(db, "PRAGMA foreign_keys") == [(1,)]


def test_foreign_key_check_is_clean(db):
    assert rows(db, "PRAGMA foreign_key_check") == []


@pytest.mark.parametrize("view", CHECK_VIEWS)
def test_check_view_is_empty(db, view):
    assert violations(db, view) == []


# --- device definition and identity ---------------------------------------------

def test_channels_are_generated(db):
    assert rows(db, "SELECT channels FROM device_definition WHERE id = 1") == [(4,)]


def test_vcm_value_and_prefix_go_together(db):
    rejects(db, "UPDATE device_definition SET vcm = 1.0 WHERE id = 2")


def test_identities_resolve_to_definitions(db):
    assert rows(db, "SELECT subversion_code, fw, definition_id FROM v_device_identity ORDER BY identity_id") == [
        (3, "5", 1), (4, "5.1.2", 1), (4, "9", 2)]


def test_identity_firmware_parts_must_be_a_prefix(db):
    rejects(db, """INSERT INTO device_identity (transport_id, family_code, subversion_code, fw_major, fw_minor, fw_patch, definition_id)
                   VALUES ('opal_kelly', 15, 3, 6, NULL, 1, 1)""")
    rejects(db, """INSERT INTO device_identity (transport_id, family_code, subversion_code, fw_major, fw_minor, definition_id)
                   VALUES ('opal_kelly', 15, 3, NULL, 1, 1)""")


def test_identity_tuple_is_unique_even_with_nulls(db):
    rejects(db, """INSERT INTO device_identity (transport_id, family_code, subversion_code, fw_major, definition_id)
                   VALUES ('opal_kelly', 15, 3, 5, 2)""")


def test_identity_with_no_firmware_is_allowed_once(db):
    insert = """INSERT INTO device_identity (transport_id, family_code, subversion_code, definition_id)
                VALUES ('opal_kelly', 15, 3, 2)"""
    db.execute(insert)
    rejects(db, insert)


def test_identity_needs_a_known_subversion(db):
    rejects(db, """INSERT INTO device_identity (transport_id, family_code, subversion_code, fw_major, definition_id)
                   VALUES ('opal_kelly', 15, 99, 1, 1)""")


def test_identity_transport_must_match_definition(db):
    db.execute("INSERT INTO device_family VALUES ('ftdi', 15, 'Ftdi384')")
    db.execute("INSERT INTO device_subversion VALUES ('ftdi', 15, 3, 'FtdiSub')")
    rejects(db, """INSERT INTO device_identity (transport_id, family_code, subversion_code, fw_major, definition_id)
                   VALUES ('ftdi', 15, 3, 1, 1)""")


# --- ranges and filters --------------------------------------------------------

def test_range_set_is_signal_or_parameter(db):
    rejects(db, """INSERT INTO range_set (definition_id, name, role_id, quantity_id, parameter_id)
                   VALUES (1, 'both', 'readout', 'current', 'membrane_tau')""")
    rejects(db, "INSERT INTO range_set (definition_id, name) VALUES (1, 'neither')")


def test_range_set_cannot_be_none(db):
    rejects(db, """INSERT INTO range_set (definition_id, name, role_id, quantity_id)
                   VALUES (1, 'nothing', 'stimulus', 'none')""")


def test_units_derive_from_quantity_or_parameter(db):
    units = dict(rows(db, "SELECT DISTINCT range_set, unit FROM v_range WHERE definition_id = 1"))
    assert units == {"vc voltage stimulus": "V", "vc current readout": "A", "cc current stimulus": "A",
                     "voltage readout": "V", "pipette capacitance": "F"}


def test_strict_rejects_wrong_type(db):
    rejects(db, "UPDATE range SET min_value = 'abc' WHERE range_set_id = 1")


def test_range_bounds_ordered(db):
    rejects(db, "UPDATE range SET min_value = 1000 WHERE range_set_id = 1")


# --- clamping modalities --------------------------------------------------------

def modality(db, **overrides):
    row = dict(definition_id=1, modality_id="vcvr", display_order=9, is_default=0,
               stimulus_quantity_id="voltage", readout_quantity_id="voltage",
               stimulus_range_set_id=1, stimulus_default_range=0,
               stimulus_filter_set_id=None, stimulus_default_filter=None,
               readout_range_set_id=4, readout_default_range=0,
               readout_filter_set_id=None, readout_default_filter=None)
    row.update(overrides)
    columns = ", ".join(row)
    marks = ", ".join("?" for _ in row)
    return f"INSERT INTO device_clamping_modality ({columns}) VALUES ({marks})", list(row.values())


def test_valid_new_modality_is_accepted(db):
    db.execute(*modality(db))
    assert violations(db, "check_missing_default_modality") == []


@pytest.mark.parametrize("overrides", [
    {"readout_range_set_id": 2},                                  # current readout in a voltage-readout modality
    {"stimulus_range_set_id": 3},                                 # current stimulus in a voltage-stimulus modality
    {"stimulus_range_set_id": 6},                                 # set of another device
    {"stimulus_quantity_id": "current"},                          # pair does not match the catalog
    {"modality_id": "nope"},                                      # unknown modality
    {"readout_default_range": 5},                                 # default not in the set
    {"readout_filter_set_id": 1, "readout_default_filter": 0},    # stimulus filters on the readout side
    {"readout_filter_set_id": 4, "readout_default_filter": 7},    # default filter not in the set
    {"display_order": 0},                                         # order already taken
    {"is_default": 1},                                            # second default
    {"stimulus_filter_set_id": 1},                                # filter set without default
    {"channels_per_board": 0},
])
def test_invalid_modality_is_rejected(db, overrides):
    sql, params = modality(db, **overrides)
    rejects(db, sql, *params)


@pytest.mark.parametrize("stimulus, accepted", [
    (dict(stimulus_range_set_id=None, stimulus_default_range=None), True),
    (dict(stimulus_range_set_id=1, stimulus_default_range=0), False),
    (dict(stimulus_range_set_id=None, stimulus_default_range=None,
          stimulus_filter_set_id=1, stimulus_default_filter=0), False),
])
def test_zero_current_clamp_has_no_stimulus(db, stimulus, accepted):
    db.execute("DELETE FROM device_clamping_modality WHERE definition_id = 1 AND modality_id = 'zcc'")
    sql, params = modality(db, modality_id="zcc", stimulus_quantity_id="none", **stimulus)
    if accepted:
        db.execute(sql, params)
    else:
        rejects(db, sql, *params)


def test_modalities_listed_in_display_order(db):
    assert rows(db, """SELECT modality_id, is_default, stimulus_ranges, readout_ranges
                       FROM v_device_modality WHERE definition_id = 1 ORDER BY display_order""") == [
        ("vc", 1, "vc voltage stimulus", "vc current readout"),
        ("zcc", 0, None, "voltage readout"),
        ("cc", 0, "cc current stimulus", "voltage readout"),
    ]


def test_channels_per_board_override_falls_back_to_device(db):
    db.execute("UPDATE device_clamping_modality SET channels_per_board = 1 WHERE modality_id = 'cc'")
    assert dict(rows(db, "SELECT modality_id, channels_per_board FROM v_device_modality WHERE definition_id = 1")) == {
        "vc": 2, "zcc": 2, "cc": 1}


def test_parameter_needs_a_range_set(db):
    rejects(db, "INSERT INTO device_modality_parameter VALUES (1, 'vc', 'membrane_tau')")


def test_parameter_needs_an_offered_modality(db):
    rejects(db, "INSERT INTO device_modality_parameter VALUES (2, 'cc', 'pipette_capacitance')")


def test_parameter_links_follow_their_modality(db):
    db.execute("DELETE FROM device_clamping_modality WHERE definition_id = 1 AND modality_id = 'cc'")
    assert rows(db, "SELECT modality_id FROM device_modality_parameter") == [("vc",)]


def test_set_in_use_cannot_be_deleted(db):
    rejects(db, "DELETE FROM range_set WHERE id = 4")


def test_detects_missing_default_modality(db):
    db.execute("UPDATE device_clamping_modality SET is_default = 0 WHERE definition_id = 2")
    assert violations(db, "check_missing_default_modality") == [(2,)]


# --- sampling -------------------------------------------------------------------

def test_sampling_rates_use_clock_dividers(db):
    assert rows(db, """SELECT s.idx, d.divider, s.sampling_mode FROM sampling_rate AS s
                       JOIN clock_divider AS d ON d.definition_id = s.definition_id AND d.idx = s.clock_divider_idx
                       WHERE s.definition_id = 2 ORDER BY s.idx""") == [(0, 4, None), (1, 2, None), (2, 1, None)]


def test_sampling_rate_needs_exactly_one_mode_source(db):
    rejects(db, "UPDATE sampling_rate SET clock_divider_idx = 0 WHERE definition_id = 1 AND idx = 0")


def test_sampling_rate_clock_divider_must_exist(db):
    rejects(db, "UPDATE sampling_rate SET clock_divider_idx = 9 WHERE definition_id = 2 AND idx = 0")


def test_single_default_sampling_rate(db):
    rejects(db, "UPDATE sampling_rate SET is_default = 1 WHERE definition_id = 1")


def test_adc_map_filter_must_exist(db):
    rejects(db, "UPDATE adc_filter_map SET filter_idx = 9 WHERE filter_set_id = 5 AND sampling_rate_idx = 0")


def test_adc_map_only_on_readout_filters(db):
    rejects(db, "INSERT INTO adc_filter_map (definition_id, filter_set_id, sampling_rate_idx, filter_idx) VALUES (1, 1, 0, 0)")


def test_adc_map_filter_set_of_another_device_is_rejected(db):
    rejects(db, "INSERT INTO adc_filter_map (definition_id, filter_set_id, sampling_rate_idx, filter_idx) VALUES (2, 2, 0, 0)")


def test_filter_in_use_cannot_be_deleted(db):
    rejects(db, "DELETE FROM filter WHERE filter_set_id = 5 AND idx = 0")


def test_detects_missing_default_sampling_rate(db):
    db.execute("UPDATE sampling_rate SET is_default = 0 WHERE definition_id = 1")
    assert violations(db, "check_missing_default_sampling_rate") == [(1,)]


# --- coder addresses ------------------------------------------------------------

def element(db, role, name):
    return rows(db, "SELECT word, bit FROM v_coder_element WHERE role_id = ? AND element = ?", role, name)


@pytest.mark.parametrize("role, name, expected", [
    ("samplingRate", "", (0, 0)),
    ("pipetteCapEnCompensation", "current_channel=0", (20, 0)),
    ("pipetteCapEnCompensation", "current_channel=3", (20, 3)),
    ("pipetteCapValCompensation.range", "current_channel=2", (25, 4)),
    ("pipetteCapValCompensation.value", "range=0,current_channel=1", (21, 8)),
    ("pipetteCapValCompensation.value", "range=2,current_channel=3", (22, 8)),
    ("calibCcVoltageOffset", "range=0,current_channel=3", (13, 0)),
])
def test_element_address(db, role, name, expected):
    assert element(db, role, name) == [expected]


def test_element_count(db):
    counts = dict(rows(db, "SELECT role_id, count(*) FROM v_coder_element GROUP BY role_id"))
    assert counts == {
        "samplingRate": 1,
        "pipetteCapEnCompensation": 4,
        "pipetteCapValCompensation.range": 4,
        "pipetteCapValCompensation.value": 12,
        "calibCcVoltageOffset": 4,
    }


def test_packing_wraps_to_next_word(db):
    db.execute("UPDATE coder_axis SET size = 20 WHERE coder_id = 2")
    assert element(db, "pipetteCapEnCompensation", "current_channel=16") == [(21, 0)]


# --- coder constraints ----------------------------------------------------------

def test_multi_coder_has_no_address(db):
    db.execute("INSERT INTO coder_role (id) VALUES ('newMulti')")
    insert = """INSERT INTO coder (definition_id, role_id, kind_id, family_id, initial_word, initial_bit, bits_num)
                VALUES (1, 'newMulti', 'MultiCoder', 'multi', ?, ?, ?)"""
    rejects(db, insert, 0, 0, 1)
    db.execute(insert, (None, None, None))


def test_addressable_coder_needs_full_address(db):
    db.execute("INSERT INTO coder_role (id) VALUES ('newBool')")
    insert = """INSERT INTO coder (definition_id, role_id, kind_id, family_id, initial_word, initial_bit, bits_num)
                VALUES (1, 'newBool', 'BoolArrayCoder', 'bool', 30, ?, 1)"""
    rejects(db, insert, None)
    db.execute(insert, (0,))


def test_role_unique_per_device(db):
    rejects(db, """INSERT INTO coder (definition_id, role_id, kind_id, family_id, initial_word, initial_bit, bits_num)
                   VALUES (1, 'samplingRate', 'BoolArrayCoder', 'bool', 30, 0, 1)""")


def test_coder_family_must_match_kind(db):
    rejects(db, "UPDATE coder SET family_id = 'double' WHERE id = 1")


def test_double_params_are_literal_xor_range_set(db):
    rejects(db, "UPDATE coder_double SET resolution = 1.0 WHERE coder_id = 4")


def test_map_items_only_on_random_coders(db):
    rejects(db, "INSERT INTO coder_map_item (coder_id, from_value, to_value) VALUES (2, 0, 1)")


def test_axis_not_allowed_on_multi(db):
    rejects(db, "INSERT INTO coder_axis VALUES (5, 'multi', 0, 'current_channel', 4, 0)")


def test_bit_out_of_word(db):
    rejects(db, "UPDATE coder SET initial_bit = 16 WHERE id = 1")


# --- devices are independent ------------------------------------------------------

def test_delete_definition_cascades(db):
    db.execute("DELETE FROM device_definition WHERE id = 1")
    for table in ("range_set", "filter_set", "device_clamping_modality", "sampling_rate",
                  "adc_filter_map", "coder", "device_identity"):
        assert rows(db, f"SELECT count(*) FROM {table} WHERE definition_id = 1") == [(0,)]
    assert rows(db, "SELECT count(*) FROM range") == [(2,)]
    assert rows(db, "SELECT count(*) FROM coder_axis") == [(0,)]
    assert rows(db, "PRAGMA foreign_key_check") == []


def test_deleting_one_device_leaves_the_other(db):
    db.execute("DELETE FROM device_definition WHERE id = 2")
    assert rows(db, "SELECT count(*) FROM filter AS f JOIN filter_set AS s ON s.id = f.filter_set_id "
                    "WHERE s.definition_id = 1") == [(8,)]


# --- check views catch what constraints cannot -------------------------------------

def test_detects_index_gap(db):
    db.execute("UPDATE filter SET idx = 7 WHERE filter_set_id = 1 AND idx = 1")
    assert violations(db, "check_index_gaps") == [("filter", 1, "vc voltage stimulus")]


def test_detects_empty_set(db):
    db.execute("INSERT INTO filter_set (definition_id, name, role_id, quantity_id) VALUES (2, 'empty', 'readout', 'voltage')")
    assert violations(db, "check_empty_set") == [("filter_set", 2, "empty")]


def test_detects_channel_axis_mismatch(db):
    db.execute("UPDATE device_definition SET channels_per_board = 4 WHERE id = 1")
    found = {(role, axis) for _, role, axis, *_ in violations(db, "check_coder_axis_size")}
    assert ("pipetteCapEnCompensation", "current_channel") in found


def test_detects_range_axis_mismatch(db):
    db.execute("DELETE FROM multi_coder_threshold WHERE range_idx = 1")
    db.execute("DELETE FROM range WHERE range_set_id = 5 AND idx = 2")
    found = {(role, axis) for _, role, axis, *_ in violations(db, "check_coder_axis_size")}
    assert found == {("pipetteCapValCompensation.value", "range")}


def test_detects_coder_overlap(db):
    db.execute("UPDATE coder SET initial_word = 20, initial_bit = 2 WHERE id = 1")
    assert violations(db, "check_coder_overlap")


def test_detects_wrong_threshold_count(db):
    db.execute("DELETE FROM multi_coder_threshold WHERE range_idx = 1")
    assert violations(db, "check_multi_coder") == [(5, "thresholds must be ranges - 1")]


def test_detects_missing_double_params(db):
    db.execute("DELETE FROM coder_double WHERE coder_id = 6")
    assert violations(db, "check_double_coder_params") == [(1, "calibCcVoltageOffset", "no parameters")]


def test_detects_range_set_of_another_device(db):
    db.execute("UPDATE coder_double SET range_set_id = 7 WHERE coder_id = 6")
    assert (1, "calibCcVoltageOffset", "range set of another device") in violations(db, "check_double_coder_params")


# --- the SQL is embedded in C++ string literals -----------------------------------

@pytest.mark.parametrize("path", sorted([DEVICEDB / "schema.sql", *(DEVICEDB / "devices").glob("*.sql")]),
                         ids=lambda p: p.name)
def test_sql_files_are_ascii(path):
    """MSVC re-encodes non-ASCII characters in narrow string literals, so the embedded SQL stays ASCII."""
    text = path.read_bytes()
    assert text.isascii(), f"non-ASCII byte at offset {next(i for i, b in enumerate(text) if b > 127)}"

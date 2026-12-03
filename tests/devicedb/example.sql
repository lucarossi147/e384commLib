-- =============================================================================
--  Example fixture: two FICTITIOUS devices exercising every part of the schema.
--    * ExamplePatchClamp: VC (default), ZCC and CC; ZCC and CC share the
--      voltage readout; Cfast exposed in VC and CC; coders as in EL07e.
--    * ExampleClockDivided: VC only, sampling rates through clock dividers.
-- =============================================================================

PRAGMA foreign_keys = ON;

INSERT INTO device_family (transport_id, code, name) VALUES ('opal_kelly', 15, 'DeviceVersion384Patch');
INSERT INTO device_subversion (transport_id, family_code, code, name) VALUES
    ('opal_kelly', 15, 3, 'DeviceSubversion384Patch_EL07e_TemperatureControl'),
    ('opal_kelly', 15, 4, 'DeviceSubversion384Patch_EL07e_MB03Mez05');

INSERT INTO device_definition (id, name, cpp_class, device_type, transport_id,
                               boards, channels_per_board, vcm, vcm_prefix_exp) VALUES
    (1, 'Example patch clamp',  'ExamplePatchClamp',   'DeviceExamplePatchClamp',   'opal_kelly', 2, 2, 1.65, 0),
    (2, 'Example clock divided', 'ExampleClockDivided', 'DeviceExampleClockDivided', 'opal_kelly', 1, 2, NULL, NULL);

-- Two boards resolve to the same definition; one has a full semver, one a single number.
INSERT INTO device_identity (transport_id, family_code, subversion_code, fw_major, fw_minor, fw_patch, definition_id) VALUES
    ('opal_kelly', 15, 3, 5, NULL, NULL, 1),
    ('opal_kelly', 15, 4, 5, 1,    2,    1),
    ('opal_kelly', 15, 4, 9, NULL, NULL, 2);

-- Ranges ----------------------------------------------------------------------

INSERT INTO range_set (id, definition_id, name, role_id, quantity_id, parameter_id) VALUES
    (1, 1, 'vc voltage stimulus',  'stimulus', 'voltage', NULL),
    (2, 1, 'vc current readout',   'readout',  'current', NULL),
    (3, 1, 'cc current stimulus',  'stimulus', 'current', NULL),
    (4, 1, 'voltage readout',      'readout',  'voltage', NULL),
    (5, 1, 'pipette capacitance',  NULL,       NULL,      'pipette_capacitance'),
    (6, 2, 'vc voltage stimulus',  'stimulus', 'voltage', NULL),
    (7, 2, 'vc current readout',   'readout',  'current', NULL);

INSERT INTO range (range_set_id, idx, label, min_value, max_value, step, prefix_exp) VALUES
    (1, 0, 'VCVoltageRange500mV',  -512.0, 511.875, 0.125, -3),
    (2, 0, 'VCCurrentRange10nA',   -10.0,  10.0,  10.0 / 32768.0,  -9),
    (2, 1, 'VCCurrentRange200nA',  -200.0, 200.0, 200.0 / 32768.0, -9),
    (3, 0, 'CCCurrentRange8nA',    -8000.0, 8000.0 - 8000.0 / 4096.0, 8000.0 / 4096.0, -12),
    (4, 0, 'CCVoltageRange1000mV', -1000.0, 1000.0, 1000.0 / 32768.0, -3),
    -- pipette capacitance, formula of Emcr384PatchClamp_prot_v04_fw_v04
    (5, 0, NULL, 3.173828125, 6.25, 0.048828125, -12),
    (5, 1, NULL, 6.34765625,  12.5, 0.09765625,  -12),
    (5, 2, NULL, 12.6953125,  25.0, 0.1953125,   -12),
    (6, 0, 'VCVoltageRange500mV',  -512.0, 511.875, 0.125, -3),
    (7, 0, 'VCCurrentRange10nA',   -10.0,  10.0,  10.0 / 32768.0,  -9);

-- Filters ---------------------------------------------------------------------

INSERT INTO filter_set (id, definition_id, name, role_id, quantity_id) VALUES
    (1, 1, 'vc voltage stimulus', 'stimulus', 'voltage'),
    (2, 1, 'vc current readout',  'readout',  'current'),
    (3, 1, 'cc current stimulus', 'stimulus', 'current'),
    (4, 1, 'voltage readout',     'readout',  'voltage'),
    (5, 2, 'vc current readout',  'readout',  'current');

INSERT INTO filter (filter_set_id, idx, label, value, prefix_exp) VALUES
    (1, 0, 'VCVoltageFilter1kHz',   1.0,   3),
    (1, 1, 'VCVoltageFilter10kHz',  10.0,  3),
    (2, 0, 'VCCurrentFilter3_6kHz', 3.6,   3),
    (2, 1, 'VCCurrentFilter10kHz',  10.0,  3),
    (2, 2, 'VCCurrentFilter25kHz',  25.0,  3),
    (3, 0, 'CCCurrentFilter1kHz',   1.0,   3),
    (4, 0, 'CCVoltageFilter3kHz',   3.0,   3),
    (4, 1, 'CCVoltageFilter10kHz',  10.0,  3),
    (5, 0, 'VCCurrentFilter16kHz',  16.0,  3),
    (5, 1, 'VCCurrentFilter100kHz', 100.0, 3);

-- Clamping modalities -----------------------------------------------------------

INSERT INTO device_clamping_modality (definition_id, modality_id, display_order, is_default,
        stimulus_quantity_id, readout_quantity_id,
        stimulus_range_set_id, stimulus_default_range, stimulus_filter_set_id, stimulus_default_filter,
        readout_range_set_id, readout_default_range, readout_filter_set_id, readout_default_filter) VALUES
    (1, 'vc',  0, 1, 'voltage', 'current', 1, 0, 1, 0,       2, 0, 2, 0),
    (1, 'zcc', 1, 0, 'none',    'voltage', NULL, NULL, NULL, NULL, 4, 0, 4, 0),
    (1, 'cc',  2, 0, 'current', 'voltage', 3, 0, 3, 0,       4, 0, 4, 1),   -- same readout, other default filter
    (2, 'vc',  0, 1, 'voltage', 'current', 6, 0, NULL, NULL, 7, 0, 5, 0);

INSERT INTO device_modality_parameter (definition_id, modality_id, parameter_id) VALUES
    (1, 'vc', 'pipette_capacitance'),
    (1, 'cc', 'pipette_capacitance');

-- Sampling --------------------------------------------------------------------

INSERT INTO sampling_rate (definition_id, idx, label, value, prefix_exp,
                           integration_step, integration_prefix_exp, sampling_mode, is_default) VALUES
    (1, 0, 'SamplingRate5kHz',  5.0,  3, 200.0, -6, 0, 1),
    (1, 1, 'SamplingRate10kHz', 10.0, 3, 100.0, -6, 0, 0),
    (1, 2, 'SamplingRate20kHz', 20.0, 3,  50.0, -6, 1, 0);

INSERT INTO adc_filter_map (definition_id, filter_set_id, sampling_rate_idx, filter_idx) VALUES
    (1, 2, 0, 0), (1, 2, 1, 1), (1, 2, 2, 2),
    (1, 4, 0, 0), (1, 4, 1, 1), (1, 4, 2, 1);

INSERT INTO clock_divider (definition_id, idx, divider) VALUES (2, 0, 1), (2, 1, 2), (2, 2, 4);

INSERT INTO sampling_rate (definition_id, idx, label, value, prefix_exp,
                           integration_step, integration_prefix_exp, clock_divider_idx, is_default) VALUES
    (2, 0, 'SamplingRate5kHz',  5.0,  3, 200.0, -6, 2, 1),
    (2, 1, 'SamplingRate10kHz', 10.0, 3, 100.0, -6, 1, 0),
    (2, 2, 'SamplingRate20kHz', 20.0, 3,  50.0, -6, 0, 0);

INSERT INTO adc_filter_map (definition_id, filter_set_id, sampling_rate_idx, filter_idx) VALUES
    (2, 5, 0, 0), (2, 5, 1, 1), (2, 5, 2, NULL);   -- no filter (-1 in C++)

-- Coders ----------------------------------------------------------------------

INSERT INTO coder_role (id, description) VALUES
    ('samplingRate',                    'sampling rate / mode selector'),
    ('pipetteCapEnCompensation',        'Cfast enable'),
    ('pipetteCapValCompensation',       'Cfast value (MultiCoder)'),
    ('pipetteCapValCompensation.range', 'Cfast value: range selector'),
    ('pipetteCapValCompensation.value', 'Cfast value: value per range'),
    ('calibCcVoltageOffset',            'CC voltage offset tuner');

INSERT INTO coder (id, definition_id, role_id, kind_id, family_id, initial_word, initial_bit, bits_num) VALUES
    (1, 1, 'samplingRate',                    'BoolArrayCoder',          'bool',   0,  0, 4),
    (2, 1, 'pipetteCapEnCompensation',        'BoolArrayCoder',          'bool',   20, 0, 1),
    (3, 1, 'pipetteCapValCompensation.range', 'BoolRandomArrayCoder',    'bool',   25, 0, 2),
    (4, 1, 'pipetteCapValCompensation.value', 'DoubleOffsetBinaryCoder', 'double', 21, 0, 6),
    (5, 1, 'pipetteCapValCompensation',       'MultiCoder',              'multi',  NULL, NULL, NULL),
    (6, 1, 'calibCcVoltageOffset',            'DoubleTwosCompCoder',     'double', 10, 0, 16);

INSERT INTO coder_axis (coder_id, family_id, axis_order, axis_kind_id, size, bit_stride) VALUES
    (2, 'bool',   0, 'current_channel', 4, 1),    -- 1 bit per channel, packed
    (3, 'bool',   0, 'current_channel', 4, 2),    -- 2 bits per channel, packed
    (4, 'double', 0, 'range',           3, 0),    -- one coder per range, same register
    (4, 'double', 1, 'current_channel', 4, 8),    -- 6-bit values in 8-bit slots
    (6, 'double', 0, 'range',           1, 0),
    (6, 'double', 1, 'current_channel', 4, 16);   -- one word per channel

INSERT INTO coder_double (coder_id, range_set_id) VALUES (4, 5), (6, 4);

INSERT INTO coder_map_item (coder_id, from_value, to_value) VALUES (3, 0, 0), (3, 1, 1), (3, 2, 3);

INSERT INTO multi_coder (coder_id, selector_coder_id, value_coder_id) VALUES (5, 3, 4);

-- threshold = range max + range step
INSERT INTO multi_coder_threshold (coder_id, range_idx, threshold) VALUES
    (5, 0, 6.25 + 0.048828125),
    (5, 1, 12.5 + 0.09765625);

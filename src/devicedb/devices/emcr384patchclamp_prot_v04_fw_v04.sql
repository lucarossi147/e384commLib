-- =============================================================================
--  Emcr384PatchClamp_prot_v04_fw_v04
--  Source: src/devices/emcr384patchclamp_prot_v04_fw_v04.cpp (constructor)
--
--  Derived values are written as the C++ expression, in the same evaluation
--  order, so SQLite computes the same doubles. Constants used below:
--      SHORT_MAX  = 32767.0        INT13_MAX = 4095.0
--      LINT32_MAX = 2147483647.0   LINT32_MIN = -LINT32_MAX - 1.0
--      clockRatio = actualClock / nominalClock = 81.92 / 102.4
--
--  Not detectable: no (family, subversion, fw) tuple maps to this class in
--  deviceTupleMapping, so it has no device_identity rows.
-- =============================================================================

PRAGMA foreign_keys = ON;

INSERT INTO device_definition (id, name, cpp_class, device_type, transport_id,
                               boards, channels_per_board, vcm, vcm_prefix_exp) VALUES
    (1, '384PatchClamp', 'Emcr384PatchClamp_prot_v04_fw_v04', 'Device384PatchClamp_prot_v04_fw_v04',
     'opal_kelly', 24, 16, NULL, NULL);

-- -----------------------------------------------------------------------------
--  Range sets
-- -----------------------------------------------------------------------------

INSERT INTO range_set (id, definition_id, name, role_id, quantity_id, parameter_id) VALUES
    ( 1, 1, 'vcVoltageRangesArray',          'stimulus', 'voltage', NULL),
    ( 2, 1, 'vcCurrentRangesArray',          'readout',  'current', NULL),
    ( 3, 1, 'ccCurrentRangesArray',          'stimulus', 'current', NULL),
    ( 4, 1, 'ccVoltageRangesArray',          'readout',  'voltage', NULL),
    ( 5, 1, 'liquidJunctionRangesArray',     NULL, NULL, 'liquid_junction'),
    ( 6, 1, 'pipetteCapacitanceRange',       NULL, NULL, 'pipette_capacitance'),
    ( 7, 1, 'membraneCapValueRange',         NULL, NULL, 'membrane_capacitance'),
    ( 8, 1, 'membraneCapTauValueRange',      NULL, NULL, 'membrane_tau'),
    ( 9, 1, 'rsCorrValueRange',              NULL, NULL, 'rs_correction'),
    (10, 1, 'rsPredGainRange',               NULL, NULL, 'rs_prediction_gain'),
    (11, 1, 'rsPredTauRange',                NULL, NULL, 'rs_prediction_tau'),
    (12, 1, 'rRShuntConductanceCalibRange',  NULL, NULL, 'rshunt_conductance'),
    (13, 1, 'calibVcVoltageGainRange',       NULL, NULL, 'calib_vc_voltage_gain'),
    (14, 1, 'calibCcCurrentGainRange',       NULL, NULL, 'calib_cc_current_gain'),
    (15, 1, 'calibVcCurrentGainRange',       NULL, NULL, 'calib_vc_current_gain'),
    (16, 1, 'calibCcVoltageGainRange',       NULL, NULL, 'calib_cc_voltage_gain'),
    (17, 1, 'protocolTimeRange',             NULL, NULL, 'protocol_time'),
    (18, 1, 'positiveProtocolTimeRange',     NULL, NULL, 'positive_protocol_time');

INSERT INTO range (range_set_id, idx, label, min_value, max_value, step, prefix_exp) VALUES
    -- VC voltage (stimulus)
    (1, 0, 'VCVoltageRange500mV', -512.0, 511.875, 0.125, -3),
    -- VC current (readout): step = max/(SHORT_MAX+1.0)
    (2, 0, 'VCCurrentRange10nA',    -10.0,  10.0,  10.0/(32767.0+1.0),  -9),
    (2, 1, 'VCCurrentRange40nALbw', -40.0,  40.0,  40.0/(32767.0+1.0),  -9),
    (2, 2, 'VCCurrentRange40nAHbw', -40.0,  40.0,  40.0/(32767.0+1.0),  -9),
    (2, 3, 'VCCurrentRange400nA',   -400.0, 400.0, 400.0/(32767.0+1.0), -9),
    -- CC current (stimulus): step = max/(INT13_MAX+1.0), then max -= step
    (3, 0, 'CCCurrentRange8nA', -8000.0, 8000.0 - 8000.0/(4095.0+1.0), 8000.0/(4095.0+1.0), -12),
    -- CC voltage (readout)
    (4, 0, 'CCVoltageRange1000mV', -1000.0, 1000.0, 1000.0/(32767.0+1.0), -3),
    -- liquidJunctionRangesArray = vcVoltageRangesArray
    (5, 0, 'VCVoltageRange500mV', -512.0, 511.875, 0.125, -3),
    -- Rs correction
    (9, 0, NULL, 0.4, 25.6, 0.4, 6),
    -- Rs prediction gain: step = 1/16, min = 1 + step, 64 values
    (10, 0, NULL, 1.0 + 1.0/16.0, (1.0 + 1.0/16.0) + (1.0/16.0)*(64.0 - 1), 1.0/16.0, 0),
    -- Rs prediction tau: step = 2/clockRatio, min = step, 256 values
    (11, 0, NULL, 2.0/(81.92/102.4), 2.0/(81.92/102.4) + (2.0/(81.92/102.4))*(256.0 - 1), 2.0/(81.92/102.4), -6),
    -- calibration gains: step = 1/1024, min = 0, max = SHORT_MAX*step
    (13, 0, NULL, 0.0, 32767.0*(1.0/1024.0), 1.0/1024.0, 0),
    (14, 0, NULL, 0.0, 32767.0*(1.0/1024.0), 1.0/1024.0, 0),
    (15, 0, NULL, 0.0, 32767.0*(1.0/1024.0), 1.0/1024.0, 0),
    (16, 0, NULL, 0.0, 32767.0*(1.0/1024.0), 1.0/1024.0, 0),
    -- protocol time: step = 1000/protocolFpgaClockFrequencyHz (10 kHz), in ms
    (17, 0, NULL, (-2147483647.0 - 1.0)*(1000.0/10.0e3), 2147483647.0*(1000.0/10.0e3), 1000.0/10.0e3, -3),
    (18, 0, NULL, 0.0,                                   2147483647.0*(1000.0/10.0e3), 1000.0/10.0e3, -3);

-- Pipette capacitance (Cfast): Rvar = 100e-3, Rfix = 80e-3, 64 values per range
WITH inj (idx, c) AS (VALUES (0, 2.5), (1, 5.0), (2, 10.0), (3, 20.0)),
     s AS (SELECT idx, c, 100.0e-3/64.0/80.0e-3*c AS step FROM inj),
     m AS (SELECT idx, step, 100.0e-3/80.0e-3*c + step AS lo FROM s)
INSERT INTO range (range_set_id, idx, label, min_value, max_value, step, prefix_exp)
SELECT 6, idx, NULL, lo, lo + (64.0 - 1.0)*step, step, -12 FROM m;

-- Membrane capacitance (Cslow): resistance ratio 2, 64 values per range
WITH inj (idx, c) AS (VALUES (0, 5.0), (1, 15.0), (2, 45.0), (3, 135.0)),
     s AS (SELECT idx, c, 2.0/64.0*c AS step, (1.0 + 2.0/64.0)*c AS lo FROM inj)
INSERT INTO range (range_set_id, idx, label, min_value, max_value, step, prefix_exp)
SELECT 7, idx, NULL, lo, lo + (64.0 - 1.0)*step, step, -12 FROM s;

-- Membrane tau: Rvar = 51.2 MOhm / clockRatio, 256 values per range
WITH cap (idx, c) AS (VALUES (0, 2.5), (1, 25.0)),
     s AS (SELECT idx, 51.2/(81.92/102.4)*c/256.0 AS step FROM cap)
INSERT INTO range (range_set_id, idx, label, min_value, max_value, step, prefix_exp)
SELECT 8, idx, NULL, step, step + (256.0 - 1.0)*step, step, -6 FROM s;

-- Shunt conductance calibration, one range per VC current range:
-- x = Istep/Vstep, step = x/16384, min = -2x, max = 2x - step
WITH x AS (SELECT i.idx, i.label, i.step/v.step AS x
           FROM range AS i JOIN range AS v ON v.range_set_id = 1 AND v.idx = 0
           WHERE i.range_set_id = 2)
INSERT INTO range (range_set_id, idx, label, min_value, max_value, step, prefix_exp)
SELECT 12, idx, label, -2.0*x, 2.0*x - x/16384.0, x/16384.0, -6 FROM x;

-- -----------------------------------------------------------------------------
--  Filter sets
-- -----------------------------------------------------------------------------

INSERT INTO filter_set (id, definition_id, name, role_id, quantity_id) VALUES
    (1, 1, 'vcVoltageFiltersArray', 'stimulus', 'voltage'),
    (2, 1, 'vcCurrentFiltersArray', 'readout',  'current'),
    (3, 1, 'ccCurrentFiltersArray', 'stimulus', 'current'),
    (4, 1, 'ccVoltageFiltersArray', 'readout',  'voltage');

INSERT INTO filter (filter_set_id, idx, label, value, prefix_exp) VALUES
    (1, 0, 'VCVoltageFilter1kHz',   1.0,   3),
    (1, 1, 'VCVoltageFilter10kHz',  10.0,  3),
    (1, 2, 'VCVoltageFilter35kHz',  35.0,  3),
    (2, 0, 'VCCurrentFilter3kHz',   3.0,   3),
    (2, 1, 'VCCurrentFilter3_6kHz', 3.6,   3),
    (2, 2, 'VCCurrentFilter10kHz',  10.0,  3),
    (2, 3, 'VCCurrentFilter12kHz',  12.0,  3),
    (2, 4, 'VCCurrentFilter25kHz',  25.0,  3),
    (2, 5, 'VCCurrentFilter30kHz',  30.0,  3),
    (2, 6, 'VCCurrentFilter100kHz', 100.0, 3),
    (2, 7, 'VCCurrentFilter120kHz', 120.0, 3),
    (3, 0, 'CCCurrentFilter1kHz',   1.0,   3),
    (3, 1, 'CCCurrentFilter10kHz',  10.0,  3),
    (3, 2, 'CCCurrentFilter35kHz',  35.0,  3),
    (4, 0, 'CCVoltageFilter3kHz',   3.0,   3),
    (4, 1, 'CCVoltageFilter3_6kHz', 3.6,   3),
    (4, 2, 'CCVoltageFilter10kHz',  10.0,  3),
    (4, 3, 'CCVoltageFilter12kHz',  12.0,  3),
    (4, 4, 'CCVoltageFilter25kHz',  25.0,  3),
    (4, 5, 'CCVoltageFilter30kHz',  30.0,  3),
    (4, 6, 'CCVoltageFilter100kHz', 100.0, 3),
    (4, 7, 'CCVoltageFilter120kHz', 120.0, 3);

-- -----------------------------------------------------------------------------
--  Clamping modalities: VC (default) and CC
-- -----------------------------------------------------------------------------

INSERT INTO device_clamping_modality (definition_id, modality_id, display_order, is_default,
        stimulus_quantity_id, readout_quantity_id,
        stimulus_range_set_id, stimulus_default_range, stimulus_filter_set_id, stimulus_default_filter,
        readout_range_set_id, readout_default_range, readout_filter_set_id, readout_default_filter) VALUES
    (1, 'vc', 0, 1, 'voltage', 'current', 1, 0, 1, 0, 2, 0, 2, 0),
    (1, 'cc', 1, 0, 'current', 'voltage', 3, 0, 3, 0, 4, 0, 4, 0);

-- VC compensations and liquid junction (enableVcCompensations), Cfast in CC (enableCcCompensations)
INSERT INTO device_modality_parameter (definition_id, modality_id, parameter_id) VALUES
    (1, 'vc', 'liquid_junction'),
    (1, 'vc', 'pipette_capacitance'),
    (1, 'vc', 'membrane_capacitance'),
    (1, 'vc', 'membrane_tau'),
    (1, 'vc', 'rs_correction'),
    (1, 'vc', 'rs_prediction_gain'),
    (1, 'vc', 'rs_prediction_tau'),
    (1, 'cc', 'pipette_capacitance');

-- -----------------------------------------------------------------------------
--  Sampling
-- -----------------------------------------------------------------------------

INSERT INTO sampling_rate (definition_id, idx, label, value, prefix_exp,
                           integration_step, integration_prefix_exp, sampling_mode, is_default) VALUES
    (1, 0, 'SamplingRate5kHz',  5.0,  3, 200.0, -6, 0, 1),
    (1, 1, 'SamplingRate10kHz', 10.0, 3, 100.0, -6, 0, 0),
    (1, 2, 'SamplingRate20kHz', 20.0, 3,  50.0, -6, 0, 0),
    (1, 3, 'SamplingRate40kHz', 40.0, 3,  25.0, -6, 0, 0),
    (1, 4, 'SamplingRate80kHz', 80.0, 3,  12.5, -6, 0, 0);

-- sr2LpfVcCurrentMap and sr2LpfCcVoltageMap
INSERT INTO adc_filter_map (definition_id, filter_set_id, sampling_rate_idx, filter_idx) VALUES
    (1, 2, 0, 1), (1, 2, 1, 2), (1, 2, 2, 4), (1, 2, 3, 5), (1, 2, 4, 6),
    (1, 4, 0, 1), (1, 4, 1, 2), (1, 4, 2, 4), (1, 4, 3, 5), (1, 4, 4, 6);

-- -----------------------------------------------------------------------------
--  Coders (in constructor order)
-- -----------------------------------------------------------------------------

INSERT OR IGNORE INTO coder_role (id, description) VALUES
    ('asicResetCoder', 'Asic reset'), ('fpgaResetCoder', 'FPGA reset'),
    ('samplingRateCoder', 'Sampling rate'), ('clampingModeCoder', 'Clamping mode'),
    ('sourceForVoltageChannelCoder', 'Voltage source'), ('sourceForCurrentChannelCoder', 'Current source'),
    ('vcCurrentRangeCoders', 'Current range VC'), ('vcVoltageRangeCoders', 'Voltage range VC'),
    ('ccCurrentRangeCoders', 'Current range CC'), ('ccVoltageRangeCoders', 'Voltage range CC'),
    ('vcCurrentFilterCoder', 'Current filter VC'), ('vcVoltageFilterCoder', 'Voltage filter VC'),
    ('ccCurrentFilterCoder', 'Current filter CC'), ('ccVoltageFilterCoder', 'Voltage filter CC'),
    ('liquidJunctionCompensationCoders', 'Liquid junction compensation'),
    ('enableStimulusCoders', 'Enable stimulus'), ('turnChannelsOnCoders', 'Turn channels on'),
    ('calSwCoders', 'CAL_SW'), ('vcSwCoders', 'VC_SW'), ('ccSwCoders', 'CC_SW'), ('vcCcSelCoders', 'VC_CC_SEL'),
    ('ccStimEnCoders', 'CC_Stim_En'),
    ('protocolIdCoder', 'Protocol id'), ('protocolItemsNumberCoder', 'Protocol items number'),
    ('protocolSweepsNumberCoder', 'Protocol sweeps number'),
    ('voltageProtocolRestCoders', 'Voltage protocol rest'), ('currentProtocolRestCoders', 'Current protocol rest'),
    ('voltageProtocolStim0Coders', NULL), ('voltageProtocolStim0StepCoders', NULL),
    ('voltageProtocolStim1Coders', NULL), ('voltageProtocolStim1StepCoders', NULL),
    ('currentProtocolStim0Coders', NULL), ('currentProtocolStim0StepCoders', NULL),
    ('currentProtocolStim1Coders', NULL), ('currentProtocolStim1StepCoders', NULL),
    ('protocolTime0Coders', NULL), ('protocolTime0StepCoders', NULL),
    ('protocolItemIdxCoders', NULL), ('protocolNextItemIdxCoders', NULL), ('protocolLoopRepetitionsCoders', NULL),
    ('protocolApplyStepsCoders', NULL), ('protocolStimHalfCoders', NULL), ('protocolItemTypeCoders', NULL),
    ('vHoldTunerCoders', 'V holding tuner'), ('cHoldTunerCoders', 'C holding tuner'),
    ('vHalfTunerCoders', 'V half tuner'), ('cHalfTunerCoders', 'C half tuner'),
    ('liquidJunctionVoltageCoders', 'Liquid junction voltage'),
    ('calibRShuntConductanceCoders', 'VC leak calibration'),
    ('calibVcVoltageGainCoders', 'VC voltage gain tuner (DAC)'), ('calibVcVoltageOffsetCoders', 'VC voltage offset tuner (DAC)'),
    ('calibCcCurrentGainCoders', 'CC current gain tuner (DAC)'), ('calibCcCurrentOffsetCoders', 'CC current offset tuner (DAC)'),
    ('calibVcCurrentGainCoders', 'VC current gain tuner (ADC)'), ('calibVcCurrentOffsetCoders', 'VC current offset tuner (ADC)'),
    ('calibCcVoltageGainCoders', 'CC voltage gain tuner (ADC)'), ('calibCcVoltageOffsetCoders', 'CC voltage offset tuner (ADC)'),
    ('pipetteCapEnCompensationCoders', 'Cfast enable'),
    ('pipetteCapValCompensationMultiCoders', 'Cfast value'),
    ('pipetteCapValCompensationMultiCoders.range', 'Cfast value: range selector'),
    ('pipetteCapValCompensationMultiCoders.value', 'Cfast value: value per range'),
    ('membraneCapEnCompensationCoders', 'Cslow enable'),
    ('membraneCapValCompensationMultiCoders', 'Cslow value'),
    ('membraneCapValCompensationMultiCoders.range', 'Cslow value: range selector'),
    ('membraneCapValCompensationMultiCoders.value', 'Cslow value: value per range'),
    ('membraneCapTauValCompensationMultiCoders', 'Cslow tau'),
    ('membraneCapTauValCompensationMultiCoders.range', 'Cslow tau: range selector'),
    ('membraneCapTauValCompensationMultiCoders.value', 'Cslow tau: value per range'),
    ('rsCorrEnCompensationCoders', 'Rs correction enable'), ('rsCorrValCompensationCoders', 'Rs correction value'),
    ('rsCorrBwCompensationCoders', 'Rs correction bandwidth'),
    ('rsPredEnCompensationCoders', 'Rs prediction enable'), ('rsPredGainCompensationCoders', 'Rs prediction gain'),
    ('rsPredTauCompensationCoders', 'Rs prediction tau'),
    ('pipetteCapCcEnCompensationCoders', 'CC Cfast enable'),
    ('pipetteCapCcValCompensationMultiCoders', 'CC Cfast value'),
    ('pipetteCapCcValCompensationMultiCoders.range', 'CC Cfast value: range selector'),
    ('pipetteCapCcValCompensationMultiCoders.value', 'CC Cfast value: value per range');

INSERT INTO coder (id, definition_id, role_id, kind_id, family_id, initial_word, initial_bit, bits_num) VALUES
    ( 1, 1, 'asicResetCoder',                  'BoolArrayCoder',          'bool',   0,    0,  1),
    ( 2, 1, 'fpgaResetCoder',                  'BoolArrayCoder',          'bool',   0,    1,  1),
    ( 3, 1, 'samplingRateCoder',               'BoolArrayCoder',          'bool',   0,    3,  4),
    ( 4, 1, 'clampingModeCoder',               'BoolArrayCoder',          'bool',   0,    7,  2),
    ( 5, 1, 'sourceForVoltageChannelCoder',    'BoolArrayCoder',          'bool',   3,    0,  4),
    ( 6, 1, 'sourceForCurrentChannelCoder',    'BoolArrayCoder',          'bool',   3,    4,  4),
    ( 7, 1, 'vcCurrentRangeCoders',             'BoolArrayCoder',          'bool',   10,   0,  4),
    ( 8, 1, 'vcVoltageRangeCoders',             'BoolArrayCoder',          'bool',   10,   4,  4),
    ( 9, 1, 'ccCurrentRangeCoders',             'BoolArrayCoder',          'bool',   10,   8,  4),
    (10, 1, 'ccVoltageRangeCoders',             'BoolArrayCoder',          'bool',   10,   12, 4),
    (11, 1, 'vcCurrentFilterCoder',            'BoolArrayCoder',          'bool',   11,   0,  4),
    (12, 1, 'vcVoltageFilterCoder',            'BoolRandomArrayCoder',    'bool',   11,   4,  4),
    (13, 1, 'ccCurrentFilterCoder',            'BoolRandomArrayCoder',    'bool',   11,   8,  4),
    (14, 1, 'ccVoltageFilterCoder',            'BoolArrayCoder',          'bool',   11,   12, 4),
    (15, 1, 'liquidJunctionCompensationCoders', 'BoolArrayCoder',          'bool',   12,   0,  1),
    (16, 1, 'enableStimulusCoders',             'BoolArrayCoder',          'bool',   36,   0,  1),
    (17, 1, 'turnChannelsOnCoders',             'BoolArrayCoder',          'bool',   60,   0,  1),
    (18, 1, 'calSwCoders',                      'BoolArrayCoder',          'bool',   84,   0,  1),
    (19, 1, 'vcSwCoders',                       'BoolArrayCoder',          'bool',   108,  0,  1),
    (20, 1, 'ccSwCoders',                       'BoolArrayCoder',          'bool',   132,  0,  1),
    (21, 1, 'vcCcSelCoders',                    'BoolArrayCoder',          'bool',   156,  0,  1),
    (22, 1, 'ccStimEnCoders',                   'BoolArrayCoder',          'bool',   180,  0,  1),
    -- protocol structure, protocolWordOffset = 204, 16 words per item
    (23, 1, 'protocolIdCoder',                 'BoolArrayCoder',          'bool',   204,  0,  16),
    (24, 1, 'protocolItemsNumberCoder',        'BoolArrayCoder',          'bool',   205,  0,  16),
    (25, 1, 'protocolSweepsNumberCoder',       'BoolArrayCoder',          'bool',   206,  0,  16),
    (26, 1, 'voltageProtocolRestCoders',        'DoubleTwosCompCoder',     'double', 207,  0,  16),
    (27, 1, 'currentProtocolRestCoders',        'DoubleTwosCompCoder',     'double', 207,  0,  16),
    (28, 1, 'voltageProtocolStim0Coders',       'DoubleTwosCompCoder',     'double', 208,  0,  32),
    (29, 1, 'voltageProtocolStim0StepCoders',   'DoubleTwosCompCoder',     'double', 210,  0,  32),
    (30, 1, 'voltageProtocolStim1Coders',       'DoubleTwosCompCoder',     'double', 212,  0,  32),
    (31, 1, 'voltageProtocolStim1StepCoders',   'DoubleTwosCompCoder',     'double', 214,  0,  32),
    (32, 1, 'currentProtocolStim0Coders',       'DoubleTwosCompCoder',     'double', 208,  0,  32),
    (33, 1, 'currentProtocolStim0StepCoders',   'DoubleTwosCompCoder',     'double', 210,  0,  32),
    (34, 1, 'currentProtocolStim1Coders',       'DoubleTwosCompCoder',     'double', 212,  0,  32),
    (35, 1, 'currentProtocolStim1StepCoders',   'DoubleTwosCompCoder',     'double', 214,  0,  32),
    (36, 1, 'protocolTime0Coders',              'DoubleOffsetBinaryCoder', 'double', 216,  0,  32),
    (37, 1, 'protocolTime0StepCoders',          'DoubleTwosCompCoder',     'double', 218,  0,  32),
    (38, 1, 'protocolItemIdxCoders',            'BoolArrayCoder',          'bool',   220,  0,  16),
    (39, 1, 'protocolNextItemIdxCoders',        'BoolArrayCoder',          'bool',   221,  0,  16),
    (40, 1, 'protocolLoopRepetitionsCoders',    'BoolArrayCoder',          'bool',   222,  0,  16),
    (41, 1, 'protocolApplyStepsCoders',         'BoolArrayCoder',          'bool',   223,  0,  1),
    (42, 1, 'protocolStimHalfCoders',           'BoolArrayCoder',          'bool',   223,  1,  1),
    (43, 1, 'protocolItemTypeCoders',           'BoolArrayCoder',          'bool',   223,  2,  4),
    -- tuners, one 16-bit word per channel
    (44, 1, 'vHoldTunerCoders',                 'DoubleTwosCompCoder',     'double', 448,  0,  16),
    (45, 1, 'cHoldTunerCoders',                 'DoubleTwosCompCoder',     'double', 448,  0,  16),
    (46, 1, 'vHalfTunerCoders',                 'DoubleTwosCompCoder',     'double', 832,  0,  16),
    (47, 1, 'cHalfTunerCoders',                 'DoubleTwosCompCoder',     'double', 832,  0,  16),
    (48, 1, 'liquidJunctionVoltageCoders',      'DoubleTwosCompCoder',     'double', 4504, 0,  16),
    (49, 1, 'calibRShuntConductanceCoders',     'DoubleTwosCompCoder',     'double', 1216, 0,  16),
    (50, 1, 'calibVcVoltageGainCoders',         'DoubleTwosCompCoder',     'double', 1600, 0,  16),
    (51, 1, 'calibVcVoltageOffsetCoders',       'DoubleTwosCompCoder',     'double', 1984, 0,  16),
    (52, 1, 'calibCcCurrentGainCoders',         'DoubleTwosCompCoder',     'double', 1600, 0,  16),
    (53, 1, 'calibCcCurrentOffsetCoders',       'DoubleTwosCompCoder',     'double', 1984, 0,  16),
    (54, 1, 'calibVcCurrentGainCoders',         'DoubleTwosCompCoder',     'double', 2368, 0,  16),
    (55, 1, 'calibVcCurrentOffsetCoders',       'DoubleTwosCompCoder',     'double', 2752, 0,  16),
    (56, 1, 'calibCcVoltageGainCoders',         'DoubleTwosCompCoder',     'double', 2368, 0,  16),
    (57, 1, 'calibCcVoltageOffsetCoders',       'DoubleTwosCompCoder',     'double', 2752, 0,  16),
    -- compensations
    (58, 1, 'pipetteCapEnCompensationCoders',            'BoolArrayCoder',          'bool',   3136, 0, 1),
    (59, 1, 'pipetteCapValCompensationMultiCoders.range',     'BoolArrayCoder',          'bool',   3160, 6, 2),
    (60, 1, 'pipetteCapValCompensationMultiCoders.value',     'DoubleOffsetBinaryCoder', 'double', 3160, 0, 6),
    (61, 1, 'pipetteCapValCompensationMultiCoders',           'MultiCoder',              'multi',  NULL, NULL, NULL),
    (62, 1, 'membraneCapEnCompensationCoders',           'BoolArrayCoder',          'bool',   3352, 0, 1),
    (63, 1, 'membraneCapValCompensationMultiCoders.range',    'BoolArrayCoder',          'bool',   3376, 6, 2),
    (64, 1, 'membraneCapValCompensationMultiCoders.value',    'DoubleOffsetBinaryCoder', 'double', 3376, 0, 6),
    (65, 1, 'membraneCapValCompensationMultiCoders',          'MultiCoder',              'multi',  NULL, NULL, NULL),
    (66, 1, 'membraneCapTauValCompensationMultiCoders.range', 'BoolArrayCoder',          'bool',   3760, 0, 1),
    (67, 1, 'membraneCapTauValCompensationMultiCoders.value', 'DoubleOffsetBinaryCoder', 'double', 3568, 0, 8),
    (68, 1, 'membraneCapTauValCompensationMultiCoders',       'MultiCoder',              'multi',  NULL, NULL, NULL),
    (69, 1, 'rsCorrEnCompensationCoders',                'BoolArrayCoder',          'bool',   3784, 0, 1),
    (70, 1, 'rsCorrValCompensationCoders',               'DoubleOffsetBinaryCoder', 'double', 3808, 0, 6),
    (71, 1, 'rsCorrBwCompensationCoders',                'BoolArrayCoder',          'bool',   4000, 0, 3),
    (72, 1, 'rsPredEnCompensationCoders',                'BoolArrayCoder',          'bool',   4096, 0, 1),
    (73, 1, 'rsPredGainCompensationCoders',              'DoubleOffsetBinaryCoder', 'double', 4120, 0, 6),
    (74, 1, 'rsPredTauCompensationCoders',               'DoubleOffsetBinaryCoder', 'double', 4312, 0, 8),
    (75, 1, 'pipetteCapCcEnCompensationCoders',          'BoolArrayCoder',          'bool',   3136, 0, 1),
    (76, 1, 'pipetteCapCcValCompensationMultiCoders.range',   'BoolArrayCoder',          'bool',   3160, 6, 2),
    (77, 1, 'pipetteCapCcValCompensationMultiCoders.value',   'DoubleOffsetBinaryCoder', 'double', 3160, 0, 6),
    (78, 1, 'pipetteCapCcValCompensationMultiCoders',         'MultiCoder',              'multi',  NULL, NULL, NULL);

-- Axes. Packed bits: stride = slot width; one word per channel: stride 16;
-- protocol items: 16 words = 256 bits; per-range coders share a register: stride 0.
-- 'item' of size 1: the C++ member is a one-element vector (one per range, one range).
INSERT INTO coder_axis (coder_id, family_id, axis_order, axis_kind_id, size, bit_stride) VALUES
    (15, 'bool', 0, 'current_channel', 384, 1),
    (16, 'bool', 0, 'current_channel', 384, 1),
    (17, 'bool', 0, 'current_channel', 384, 1),
    (18, 'bool', 0, 'current_channel', 384, 1),
    (19, 'bool', 0, 'current_channel', 384, 1),
    (20, 'bool', 0, 'current_channel', 384, 1),
    (21, 'bool', 0, 'current_channel', 384, 1),
    (22, 'bool', 0, 'current_channel', 384, 1),
    (7,  'bool',   0, 'item', 1, 0),
    (8,  'bool',   0, 'item', 1, 0),
    (9,  'bool',   0, 'item', 1, 0),
    (10, 'bool',   0, 'item', 1, 0),
    (26, 'double', 0, 'item', 1, 0),
    (27, 'double', 0, 'item', 1, 0),
    (28, 'double', 0, 'item', 1, 0), (28, 'double', 1, 'protocol_item', 15, 256),
    (29, 'double', 0, 'item', 1, 0), (29, 'double', 1, 'protocol_item', 15, 256),
    (30, 'double', 0, 'item', 1, 0), (30, 'double', 1, 'protocol_item', 15, 256),
    (31, 'double', 0, 'item', 1, 0), (31, 'double', 1, 'protocol_item', 15, 256),
    (32, 'double', 0, 'item', 1, 0), (32, 'double', 1, 'protocol_item', 15, 256),
    (33, 'double', 0, 'item', 1, 0), (33, 'double', 1, 'protocol_item', 15, 256),
    (34, 'double', 0, 'item', 1, 0), (34, 'double', 1, 'protocol_item', 15, 256),
    (35, 'double', 0, 'item', 1, 0), (35, 'double', 1, 'protocol_item', 15, 256),
    (36, 'double', 0, 'protocol_item', 15, 256),
    (37, 'double', 0, 'protocol_item', 15, 256),
    (38, 'bool',   0, 'protocol_item', 15, 256),
    (39, 'bool',   0, 'protocol_item', 15, 256),
    (40, 'bool',   0, 'protocol_item', 15, 256),
    (41, 'bool',   0, 'protocol_item', 15, 256),
    (42, 'bool',   0, 'protocol_item', 15, 256),
    (43, 'bool',   0, 'protocol_item', 15, 256),
    (44, 'double', 0, 'range', 1, 0), (44, 'double', 1, 'current_channel', 384, 16),
    (45, 'double', 0, 'range', 1, 0), (45, 'double', 1, 'current_channel', 384, 16),
    (46, 'double', 0, 'range', 1, 0), (46, 'double', 1, 'current_channel', 384, 16),
    (47, 'double', 0, 'range', 1, 0), (47, 'double', 1, 'current_channel', 384, 16),
    (48, 'double', 0, 'range', 1, 0), (48, 'double', 1, 'current_channel', 384, 16),
    (49, 'double', 0, 'range', 4, 0), (49, 'double', 1, 'current_channel', 384, 16),
    (50, 'double', 0, 'current_channel', 384, 16),
    (51, 'double', 0, 'range', 1, 0), (51, 'double', 1, 'current_channel', 384, 16),
    (52, 'double', 0, 'current_channel', 384, 16),
    (53, 'double', 0, 'range', 1, 0), (53, 'double', 1, 'current_channel', 384, 16),
    (54, 'double', 0, 'current_channel', 384, 16),
    (55, 'double', 0, 'range', 4, 0), (55, 'double', 1, 'current_channel', 384, 16),
    (56, 'double', 0, 'current_channel', 384, 16),
    (57, 'double', 0, 'range', 1, 0), (57, 'double', 1, 'current_channel', 384, 16),
    (58, 'bool',   0, 'current_channel', 384, 1),
    (59, 'bool',   0, 'current_channel', 384, 8),
    (60, 'double', 0, 'current_channel', 384, 8), (60, 'double', 1, 'range', 4, 0),
    (62, 'bool',   0, 'current_channel', 384, 1),
    (63, 'bool',   0, 'current_channel', 384, 8),
    (64, 'double', 0, 'current_channel', 384, 8), (64, 'double', 1, 'range', 4, 0),
    (66, 'bool',   0, 'current_channel', 384, 1),
    (67, 'double', 0, 'current_channel', 384, 8), (67, 'double', 1, 'range', 2, 0),
    (69, 'bool',   0, 'current_channel', 384, 1),
    (70, 'double', 0, 'current_channel', 384, 8),
    (71, 'bool',   0, 'current_channel', 384, 4),
    (72, 'bool',   0, 'current_channel', 384, 1),
    (73, 'double', 0, 'current_channel', 384, 8),
    (74, 'double', 0, 'current_channel', 384, 8),
    (75, 'bool',   0, 'current_channel', 384, 1),
    (76, 'bool',   0, 'current_channel', 384, 8),
    (77, 'double', 0, 'current_channel', 384, 8), (77, 'double', 1, 'range', 4, 0);

-- Double coder parameters. Protocol coders are literal: resolution is the
-- range step, bounds are the 16-bit full scale (-res*32768, +res*65535).
INSERT INTO coder_double (coder_id, range_set_id, resolution, min_value, max_value) VALUES
    (26, NULL, 0.125, -0.125*32768.0, -0.125*32768.0 + 0.125*65535.0),
    (27, NULL, 8000.0/(4095.0+1.0), -(8000.0/(4095.0+1.0))*32768.0,
               -(8000.0/(4095.0+1.0))*32768.0 + (8000.0/(4095.0+1.0))*65535.0),
    (28, NULL, 0.125, -0.125*32768.0, -0.125*32768.0 + 0.125*65535.0),
    (29, NULL, 0.125, -0.125*32768.0, -0.125*32768.0 + 0.125*65535.0),
    (30, NULL, 0.125, -0.125*32768.0, -0.125*32768.0 + 0.125*65535.0),
    (31, NULL, 0.125, -0.125*32768.0, -0.125*32768.0 + 0.125*65535.0),
    (32, NULL, 8000.0/(4095.0+1.0), -(8000.0/(4095.0+1.0))*32768.0,
               -(8000.0/(4095.0+1.0))*32768.0 + (8000.0/(4095.0+1.0))*65535.0),
    (33, NULL, 8000.0/(4095.0+1.0), -(8000.0/(4095.0+1.0))*32768.0,
               -(8000.0/(4095.0+1.0))*32768.0 + (8000.0/(4095.0+1.0))*65535.0),
    (34, NULL, 8000.0/(4095.0+1.0), -(8000.0/(4095.0+1.0))*32768.0,
               -(8000.0/(4095.0+1.0))*32768.0 + (8000.0/(4095.0+1.0))*65535.0),
    (35, NULL, 8000.0/(4095.0+1.0), -(8000.0/(4095.0+1.0))*32768.0,
               -(8000.0/(4095.0+1.0))*32768.0 + (8000.0/(4095.0+1.0))*65535.0);

INSERT INTO coder_double (coder_id, range_set_id) VALUES
    (36, 18), (37, 17),
    (44, 1), (45, 3), (46, 1), (47, 3), (48, 5), (49, 12),
    (50, 13), (51, 1), (52, 14), (53, 3), (54, 15), (55, 2), (56, 16), (57, 4),
    (60, 6), (64, 7), (67, 8), (70, 9), (73, 10), (74, 11), (77, 6);

INSERT INTO coder_map_item (coder_id, from_value, to_value) VALUES
    (12, 0, 0), (12, 1, 2), (12, 2, 3),
    (13, 0, 0), (13, 1, 2), (13, 2, 3);

INSERT INTO multi_coder (coder_id, selector_coder_id, value_coder_id) VALUES
    (61, 59, 60), (65, 63, 64), (68, 66, 67), (78, 76, 77);

-- Cfast and Cslow: mean of this range's max and the next range's min.
-- Cslow tau: this range's max + step.
WITH m (coder_id, set_id) AS (VALUES (61, 6), (65, 7), (78, 6))
INSERT INTO multi_coder_threshold (coder_id, range_idx, threshold)
SELECT m.coder_id, a.idx, 0.5*(a.max_value + b.min_value)
FROM m
JOIN range AS a ON a.range_set_id = m.set_id
JOIN range AS b ON b.range_set_id = m.set_id AND b.idx = a.idx + 1;

INSERT INTO multi_coder_threshold (coder_id, range_idx, threshold)
SELECT 68, idx, max_value + step FROM range WHERE range_set_id = 8 AND idx = 0;

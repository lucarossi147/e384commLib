-- =============================================================================
--  e384commLib device model — SQLite schema (>= 3.37 for STRICT tables)
--
--  Design rules
--  * Every table is STRICT; every relation is a declared FOREIGN KEY, so a
--    viewer can draw the full ER diagram.
--  * Lookup tables replace the C++ enums: adding a kind is an INSERT, not a
--    schema change.
--  * No inheritance: a device definition owns all of its data. Deriving a
--    device from another one is a copy (clone); the two are then independent.
--  * Constant "tag" columns (e.g. role_id DEFAULT 'readout' CHECK (= 'readout'))
--    let a composite foreign key check the *kind* of the row it points to, so
--    a readout slot cannot reference a stimulus set.
--  * Rules SQLite cannot express as constraints live in check_* views: each one
--    returns the violating rows and must be empty (the tests assert it).
-- =============================================================================

PRAGMA foreign_keys = ON;
PRAGMA journal_mode = WAL;   -- ignored (reports 'memory') for in-memory DBs

-- -----------------------------------------------------------------------------
--  1. Reference data
-- -----------------------------------------------------------------------------

CREATE TABLE unit_prefix (
    exponent INTEGER PRIMARY KEY,           -- power of ten
    name     TEXT    NOT NULL UNIQUE,       -- C++ UnitPfx_t enumerator
    symbol   TEXT    NOT NULL UNIQUE
) STRICT;

INSERT INTO unit_prefix (exponent, name, symbol) VALUES
    (-15, 'UnitPfxFemto', 'f'), (-12, 'UnitPfxPico', 'p'), (-9, 'UnitPfxNano', 'n'),
    ( -6, 'UnitPfxMicro', 'u'), ( -3, 'UnitPfxMilli', 'm'), ( 0, 'UnitPfxNone', ''),
    (  3, 'UnitPfxKilo',  'k'), (  6, 'UnitPfxMega',  'M'), ( 9, 'UnitPfxGiga', 'G'),
    ( 12, 'UnitPfxTera',  'T'), ( 15, 'UnitPfxPeta',  'P');

CREATE TABLE unit (
    symbol TEXT PRIMARY KEY,                -- as written in Measurement_t.unit
    name   TEXT NOT NULL UNIQUE
) STRICT;

INSERT INTO unit (symbol, name) VALUES
    ('A', 'ampere'), ('V', 'volt'), ('Hz', 'hertz'), ('s', 'second'),
    ('F', 'farad'), ('Ohm', 'ohm'), ('S', 'siemens'), ('', 'dimensionless');

-- USB backend; each one has its own family/subversion code space.
CREATE TABLE transport (
    id          TEXT PRIMARY KEY,
    description TEXT NOT NULL
) STRICT;

INSERT INTO transport (id, description) VALUES
    ('opal_kelly',  'Opal Kelly FrontPanel (EmcrOpalKellyDevice)'),
    ('ftdi',        'FTDI D2XX / libMPSSE (EmcrFtdiDevice)'),
    ('cypress_fx3', 'Cypress FX3 via e384_cyusb.dll (EmcrUdbDevice)');

-- What a DAC drives or an ADC reads. 'none' exists only on the stimulus side
-- (zero current clamp: the stimulus DAC is disconnected).
CREATE TABLE quantity (
    id   TEXT PRIMARY KEY,
    unit TEXT REFERENCES unit (symbol),
    CHECK ((id = 'none') = (unit IS NULL))
) STRICT;

INSERT INTO quantity (id, unit) VALUES ('voltage', 'V'), ('current', 'A'), ('none', NULL);

CREATE TABLE signal_role (
    id          TEXT PRIMARY KEY,
    description TEXT NOT NULL
) STRICT;

INSERT INTO signal_role (id, description) VALUES
    ('stimulus', 'DAC side: what the device applies'),
    ('readout',  'ADC side: what the device measures');

-- Settable quantities that are not a stimulus or a readout: compensations,
-- calibration tuners, protocol timing. Units come from here, not from the rows.
CREATE TABLE parameter (
    id          TEXT PRIMARY KEY,
    unit        TEXT NOT NULL REFERENCES unit (symbol),
    description TEXT NOT NULL
) STRICT;

INSERT INTO parameter (id, unit, description) VALUES
    ('liquid_junction',        'V',   'liquidJunctionRangesArray'),
    ('pipette_capacitance',    'F',   'pipetteCapacitanceRange (Cfast, ASIC domain)'),
    ('membrane_capacitance',   'F',   'membraneCapValueRange (Cslow, ASIC domain)'),
    ('membrane_tau',           's',   'membraneCapTauValueRange'),
    ('rs_correction',          'Ohm', 'rsCorrValueRange'),
    ('rs_prediction_gain',     '',    'rsPredGainRange'),
    ('rs_prediction_tau',      's',   'rsPredTauRange'),
    ('rshunt_conductance',     'S',   'rRShuntConductanceCalibRange, one range per VC current range'),
    ('calib_vc_voltage_gain',  '',    'calibVcVoltageGainRange (DAC)'),
    ('calib_cc_current_gain',  '',    'calibCcCurrentGainRange (DAC)'),
    ('calib_vc_current_gain',  '',    'calibVcCurrentGainRange (ADC)'),
    ('calib_cc_voltage_gain',  '',    'calibCcVoltageGainRange (ADC)'),
    ('protocol_time',          's',   'protocolTimeRange'),
    ('positive_protocol_time', 's',   'positiveProtocolTimeRange');

-- The catalog of clamping modalities and the stimulus/readout pair each one is.
-- Several modalities may share a pair (CC and dynamic clamp), so the pair is
-- an attribute, not the key.
CREATE TABLE clamping_modality (
    id                   TEXT PRIMARY KEY,
    cpp_name             TEXT NOT NULL UNIQUE,      -- ClampingModality_t enumerator
    name                 TEXT NOT NULL UNIQUE,
    stimulus_quantity_id TEXT NOT NULL REFERENCES quantity (id),
    readout_quantity_id  TEXT NOT NULL REFERENCES quantity (id) CHECK (readout_quantity_id <> 'none'),
    UNIQUE (id, stimulus_quantity_id, readout_quantity_id)
) STRICT;

INSERT INTO clamping_modality (id, cpp_name, name, stimulus_quantity_id, readout_quantity_id) VALUES
    ('vc',   'VOLTAGE_CLAMP',              'Voltage clamp',                     'voltage', 'current'),
    ('zcc',  'ZERO_CURRENT_CLAMP',         'Zero current clamp',                'none',    'voltage'),
    ('cc',   'CURRENT_CLAMP',              'Current clamp',                     'current', 'voltage'),
    ('dc',   'DYNAMIC_CLAMP',              'Dynamic clamp',                     'current', 'voltage'),
    ('vcvr', 'VOLTAGE_CLAMP_VOLTAGE_READ', 'Voltage clamp, voltage readout',    'voltage', 'voltage'),
    ('cccr', 'CURRENT_CLAMP_CURRENT_READ', 'Current clamp, current readout',    'current', 'current');

-- -----------------------------------------------------------------------------
--  2. Devices
--
--  device_definition is the abstract device: everything else hangs off it.
--  device_identity is detection: which (family, subversion, firmware) tuples
--  resolve to which definition. Many tuples may share one definition.
-- -----------------------------------------------------------------------------

CREATE TABLE device_family (                -- C++ DeviceVersion_t, per transport
    transport_id TEXT    NOT NULL REFERENCES transport (id),
    code         INTEGER NOT NULL CHECK (code BETWEEN 0 AND 255),
    name         TEXT    NOT NULL,
    PRIMARY KEY (transport_id, code),
    UNIQUE (transport_id, name)
) STRICT;

CREATE TABLE device_subversion (            -- C++ DeviceSubversion_t, per family
    transport_id TEXT    NOT NULL,
    family_code  INTEGER NOT NULL,
    code         INTEGER NOT NULL CHECK (code BETWEEN 0 AND 255),
    name         TEXT    NOT NULL,
    PRIMARY KEY (transport_id, family_code, code),
    FOREIGN KEY (transport_id, family_code) REFERENCES device_family (transport_id, code)
) STRICT;

CREATE TABLE device_definition (
    id                 INTEGER PRIMARY KEY,
    name               TEXT    NOT NULL,                -- deviceName, shown to the user (not unique)
    cpp_class          TEXT    UNIQUE,                  -- traceability while migrating; NULL for new devices
    device_type        TEXT    UNIQUE,                  -- DeviceTypes_t, for the compatibility layer
    transport_id       TEXT    NOT NULL REFERENCES transport (id),
    boards             INTEGER NOT NULL CHECK (boards >= 1),
    channels_per_board INTEGER NOT NULL CHECK (channels_per_board >= 1),
    channels           INTEGER GENERATED ALWAYS AS (boards * channels_per_board) VIRTUAL,
    vcm                REAL,                            -- ASIC common-mode voltage, NULL = not defined
    vcm_prefix_exp     INTEGER REFERENCES unit_prefix (exponent),
    CHECK ((vcm IS NULL) = (vcm_prefix_exp IS NULL)),
    UNIQUE (id, transport_id)
) STRICT;

-- Firmware follows semver but may be a single number: missing trailing parts
-- are NULL and act as wildcards (detection picks the most specific match).
CREATE TABLE device_identity (
    id              INTEGER PRIMARY KEY,
    transport_id    TEXT    NOT NULL,
    family_code     INTEGER NOT NULL,
    subversion_code INTEGER NOT NULL,
    fw_major        INTEGER CHECK (fw_major >= 0),
    fw_minor        INTEGER CHECK (fw_minor >= 0),
    fw_patch        INTEGER CHECK (fw_patch >= 0),
    definition_id   INTEGER NOT NULL,
    CHECK (fw_minor IS NULL OR fw_major IS NOT NULL),
    CHECK (fw_patch IS NULL OR fw_minor IS NOT NULL),
    FOREIGN KEY (transport_id, family_code, subversion_code)
        REFERENCES device_subversion (transport_id, family_code, code),
    FOREIGN KEY (definition_id, transport_id)
        REFERENCES device_definition (id, transport_id) ON DELETE CASCADE
) STRICT;

-- coalesce: SQLite treats NULLs as distinct in a plain UNIQUE.
CREATE UNIQUE INDEX device_identity_tuple ON device_identity (
    transport_id, family_code, subversion_code,
    coalesce(fw_major, -1), coalesce(fw_minor, -1), coalesce(fw_patch, -1));

-- -----------------------------------------------------------------------------
--  3. Ranges, filters, clamping modalities
--
--  A range set is either a signal path (role + quantity) or a parameter,
--  never both. Filter sets are always signal paths. Units derive from the
--  quantity or the parameter; filters are always in Hz.
-- -----------------------------------------------------------------------------

CREATE TABLE range_set (
    id            INTEGER PRIMARY KEY,
    definition_id INTEGER NOT NULL REFERENCES device_definition (id) ON DELETE CASCADE,
    name          TEXT    NOT NULL,
    role_id       TEXT    REFERENCES signal_role (id),
    quantity_id   TEXT    REFERENCES quantity (id) CHECK (quantity_id <> 'none'),
    parameter_id  TEXT    REFERENCES parameter (id),
    CHECK (CASE WHEN parameter_id IS NULL THEN role_id IS NOT NULL AND quantity_id IS NOT NULL
                ELSE role_id IS NULL AND quantity_id IS NULL END),
    UNIQUE (definition_id, name),
    UNIQUE (definition_id, parameter_id),
    UNIQUE (id, definition_id),
    UNIQUE (id, definition_id, role_id, quantity_id)
) STRICT;

CREATE TABLE range (
    range_set_id INTEGER NOT NULL REFERENCES range_set (id) ON DELETE CASCADE,
    idx          INTEGER NOT NULL CHECK (idx >= 0),
    label        TEXT,                                  -- original enumerator, e.g. 'VCCurrentRange10nA'
    min_value    REAL    NOT NULL,
    max_value    REAL    NOT NULL,
    step         REAL    NOT NULL CHECK (step > 0),
    prefix_exp   INTEGER NOT NULL REFERENCES unit_prefix (exponent),
    PRIMARY KEY (range_set_id, idx),
    CHECK (min_value <= max_value)
) STRICT;

CREATE TABLE filter_set (
    id            INTEGER PRIMARY KEY,
    definition_id INTEGER NOT NULL REFERENCES device_definition (id) ON DELETE CASCADE,
    name          TEXT    NOT NULL,
    role_id       TEXT    NOT NULL REFERENCES signal_role (id),
    quantity_id   TEXT    NOT NULL REFERENCES quantity (id) CHECK (quantity_id <> 'none'),
    UNIQUE (definition_id, name),
    UNIQUE (id, definition_id, role_id),
    UNIQUE (id, definition_id, role_id, quantity_id)
) STRICT;

CREATE TABLE filter (
    filter_set_id INTEGER NOT NULL REFERENCES filter_set (id) ON DELETE CASCADE,
    idx           INTEGER NOT NULL CHECK (idx >= 0),   -- display order
    label         TEXT,
    value         REAL    NOT NULL CHECK (value > 0),  -- cut-off frequency, Hz scaled by prefix
    prefix_exp    INTEGER NOT NULL REFERENCES unit_prefix (exponent),
    PRIMARY KEY (filter_set_id, idx)
) STRICT;

-- The configurations a device offers. Each one names the sets its stimulus
-- and readout use, and their defaults. Composite foreign keys guarantee that
-- every set belongs to this device and has the role and quantity the
-- modality requires, and that every default exists in its set.
CREATE TABLE device_clamping_modality (
    definition_id           INTEGER NOT NULL REFERENCES device_definition (id) ON DELETE CASCADE,
    modality_id             TEXT    NOT NULL,
    display_order           INTEGER NOT NULL CHECK (display_order >= 0),
    is_default              INTEGER NOT NULL DEFAULT 0 CHECK (is_default IN (0, 1)),
    channels_per_board      INTEGER CHECK (channels_per_board >= 1),   -- NULL = the device's
    stimulus_quantity_id    TEXT    NOT NULL,
    readout_quantity_id     TEXT    NOT NULL,
    stimulus_role_id        TEXT    NOT NULL DEFAULT 'stimulus' CHECK (stimulus_role_id = 'stimulus'),
    readout_role_id         TEXT    NOT NULL DEFAULT 'readout'  CHECK (readout_role_id = 'readout'),
    stimulus_range_set_id   INTEGER,
    stimulus_default_range  INTEGER,
    stimulus_filter_set_id  INTEGER,
    stimulus_default_filter INTEGER,
    readout_range_set_id    INTEGER NOT NULL,
    readout_default_range   INTEGER NOT NULL,
    readout_filter_set_id   INTEGER,
    readout_default_filter  INTEGER,
    PRIMARY KEY (definition_id, modality_id),
    UNIQUE (definition_id, display_order),
    CHECK ((stimulus_quantity_id = 'none') = (stimulus_range_set_id IS NULL)),
    CHECK (stimulus_quantity_id <> 'none' OR stimulus_filter_set_id IS NULL),
    CHECK ((stimulus_range_set_id IS NULL)  = (stimulus_default_range IS NULL)),
    CHECK ((stimulus_filter_set_id IS NULL) = (stimulus_default_filter IS NULL)),
    CHECK ((readout_filter_set_id IS NULL)  = (readout_default_filter IS NULL)),
    FOREIGN KEY (modality_id, stimulus_quantity_id, readout_quantity_id)
        REFERENCES clamping_modality (id, stimulus_quantity_id, readout_quantity_id),
    FOREIGN KEY (stimulus_range_set_id, definition_id, stimulus_role_id, stimulus_quantity_id)
        REFERENCES range_set (id, definition_id, role_id, quantity_id),
    FOREIGN KEY (readout_range_set_id, definition_id, readout_role_id, readout_quantity_id)
        REFERENCES range_set (id, definition_id, role_id, quantity_id),
    FOREIGN KEY (stimulus_filter_set_id, definition_id, stimulus_role_id, stimulus_quantity_id)
        REFERENCES filter_set (id, definition_id, role_id, quantity_id),
    FOREIGN KEY (readout_filter_set_id, definition_id, readout_role_id, readout_quantity_id)
        REFERENCES filter_set (id, definition_id, role_id, quantity_id),
    FOREIGN KEY (stimulus_range_set_id, stimulus_default_range)   REFERENCES range (range_set_id, idx),
    FOREIGN KEY (readout_range_set_id, readout_default_range)     REFERENCES range (range_set_id, idx),
    FOREIGN KEY (stimulus_filter_set_id, stimulus_default_filter) REFERENCES filter (filter_set_id, idx),
    FOREIGN KEY (readout_filter_set_id, readout_default_filter)   REFERENCES filter (filter_set_id, idx)
) STRICT;

CREATE UNIQUE INDEX device_clamping_modality_one_default
    ON device_clamping_modality (definition_id) WHERE is_default = 1;

-- Which parameters (compensations, liquid junction, ...) a modality exposes.
-- The device must have a range set for the parameter.
CREATE TABLE device_modality_parameter (
    definition_id INTEGER NOT NULL,
    modality_id   TEXT    NOT NULL,
    parameter_id  TEXT    NOT NULL,
    PRIMARY KEY (definition_id, modality_id, parameter_id),
    FOREIGN KEY (definition_id, modality_id)
        REFERENCES device_clamping_modality (definition_id, modality_id) ON DELETE CASCADE,
    FOREIGN KEY (definition_id, parameter_id)
        REFERENCES range_set (definition_id, parameter_id) ON DELETE CASCADE
) STRICT, WITHOUT ROWID;

-- -----------------------------------------------------------------------------
--  4. Sampling: clock dividers, sampling rates, ADC filter map
--     (re-keyed only; under review)
-- -----------------------------------------------------------------------------

CREATE TABLE clock_divider (
    definition_id INTEGER NOT NULL REFERENCES device_definition (id) ON DELETE CASCADE,
    idx           INTEGER NOT NULL CHECK (idx >= 0),
    divider       INTEGER NOT NULL CHECK (divider > 0),
    PRIMARY KEY (definition_id, idx)
) STRICT;

-- The C++ sr2srm map is overloaded: a clock-divider index on some devices
-- (EL08b), a sampling mode elsewhere. Exactly one of the two columns is set.
CREATE TABLE sampling_rate (
    definition_id          INTEGER NOT NULL REFERENCES device_definition (id) ON DELETE CASCADE,
    idx                    INTEGER NOT NULL CHECK (idx >= 0),   -- display order
    label                  TEXT,
    value                  REAL    NOT NULL CHECK (value > 0),              -- realSamplingRatesArray, Hz
    prefix_exp             INTEGER NOT NULL REFERENCES unit_prefix (exponent),
    integration_step       REAL    NOT NULL CHECK (integration_step > 0),   -- integrationStepArray, s
    integration_prefix_exp INTEGER NOT NULL REFERENCES unit_prefix (exponent),
    sampling_mode          INTEGER CHECK (sampling_mode >= 0),
    clock_divider_idx      INTEGER,
    is_default             INTEGER NOT NULL DEFAULT 0 CHECK (is_default IN (0, 1)),
    PRIMARY KEY (definition_id, idx),
    CHECK ((sampling_mode IS NULL) <> (clock_divider_idx IS NULL)),
    FOREIGN KEY (definition_id, clock_divider_idx) REFERENCES clock_divider (definition_id, idx)
) STRICT;

CREATE UNIQUE INDEX sampling_rate_one_default ON sampling_rate (definition_id) WHERE is_default = 1;

-- sr2LpfVcCurrentMap / sr2LpfCcVoltageMap: the readout filter applied at each
-- sampling rate. filter_idx NULL = "no filter" (-1 in C++).
CREATE TABLE adc_filter_map (
    definition_id     INTEGER NOT NULL REFERENCES device_definition (id) ON DELETE CASCADE,
    filter_set_id     INTEGER NOT NULL,
    role_id           TEXT    NOT NULL DEFAULT 'readout' CHECK (role_id = 'readout'),
    sampling_rate_idx INTEGER NOT NULL,
    filter_idx        INTEGER CHECK (filter_idx >= 0),
    PRIMARY KEY (definition_id, filter_set_id, sampling_rate_idx),
    FOREIGN KEY (filter_set_id, definition_id, role_id) REFERENCES filter_set (id, definition_id, role_id),
    FOREIGN KEY (definition_id, sampling_rate_idx)
        REFERENCES sampling_rate (definition_id, idx) ON UPDATE CASCADE ON DELETE CASCADE,
    FOREIGN KEY (filter_set_id, filter_idx) REFERENCES filter (filter_set_id, idx) ON UPDATE CASCADE
) STRICT;

-- -----------------------------------------------------------------------------
--  5. Command coders (TX register map)  (re-keyed only; under review)
--
--  A coder row is a *family* of C++ coder objects (e.g. the 384 elements of
--  pipetteCapEnCompensationCoders). Its elements are laid out by axes:
--      absolute bit = initial_word * 16 + initial_bit + sum(index_i * bit_stride_i)
--  16 = CMC_BITS_PER_WORD. This covers bit packing (stride = bits_num),
--  one word per channel (stride = 16), protocol items (stride = 16 * words per
--  item) and per-range coders sharing a register (stride = 0).
-- -----------------------------------------------------------------------------

CREATE TABLE coder_family (
    id TEXT PRIMARY KEY
) STRICT;

INSERT INTO coder_family (id) VALUES ('bool'), ('double'), ('float'), ('multi');

CREATE TABLE coder_kind (
    id        TEXT PRIMARY KEY,             -- C++ class name
    family_id TEXT NOT NULL REFERENCES coder_family (id),
    UNIQUE (id, family_id)
) STRICT;

INSERT INTO coder_kind (id, family_id) VALUES
    ('BoolArrayCoder', 'bool'), ('BoolNegatedArrayCoder', 'bool'),
    ('BoolRandomArrayCoder', 'bool'), ('BoolOneHotCoder', 'bool'),
    ('DoubleTwosCompCoder', 'double'), ('DoubleOffsetBinaryCoder', 'double'),
    ('DoubleSignAbsCoder', 'double'), ('FloatCoder', 'float'), ('MultiCoder', 'multi');

-- What a coder drives; the C++ member name without the Coder(s) suffix.
-- Parts of a MultiCoder get their own role (e.g. '<role>.range', '<role>.value').
CREATE TABLE coder_role (
    id          TEXT PRIMARY KEY,
    description TEXT
) STRICT;

CREATE TABLE axis_kind (
    id          TEXT PRIMARY KEY,
    description TEXT NOT NULL
) STRICT;

INSERT INTO axis_kind (id, description) VALUES
    ('current_channel', 'one element per current channel'),
    ('voltage_channel', 'one element per voltage channel'),
    ('board',           'one element per board'),
    ('range',           'one element per range of the coder''s range set'),
    ('protocol_item',   'one element per protocol item'),
    ('item',            'generic fixed-size array');

CREATE TABLE coder (
    id            INTEGER PRIMARY KEY,
    definition_id INTEGER NOT NULL REFERENCES device_definition (id) ON DELETE CASCADE,
    role_id       TEXT    NOT NULL REFERENCES coder_role (id),
    kind_id       TEXT    NOT NULL,
    family_id     TEXT    NOT NULL,
    initial_word  INTEGER CHECK (initial_word >= 0),
    initial_bit   INTEGER CHECK (initial_bit BETWEEN 0 AND 15),
    bits_num      INTEGER CHECK (bits_num BETWEEN 1 AND 64),
    UNIQUE (definition_id, role_id),
    UNIQUE (id, family_id),
    UNIQUE (id, kind_id),
    CHECK (CASE family_id
               WHEN 'multi' THEN initial_word IS NULL AND initial_bit IS NULL AND bits_num IS NULL
               ELSE initial_word IS NOT NULL AND initial_bit IS NOT NULL AND bits_num IS NOT NULL
           END),
    CHECK (family_id <> 'float' OR bits_num = 32),
    FOREIGN KEY (kind_id, family_id) REFERENCES coder_kind (id, family_id)
) STRICT;

CREATE TABLE coder_axis (
    coder_id     INTEGER NOT NULL,
    family_id    TEXT    NOT NULL CHECK (family_id <> 'multi'),   -- a MultiCoder takes its parts' layout
    axis_order   INTEGER NOT NULL CHECK (axis_order >= 0),        -- 0 = outermost C++ index
    axis_kind_id TEXT    NOT NULL REFERENCES axis_kind (id),
    size         INTEGER NOT NULL CHECK (size >= 1),
    bit_stride   INTEGER NOT NULL CHECK (bit_stride >= 0),
    PRIMARY KEY (coder_id, axis_order),
    UNIQUE (coder_id, axis_kind_id),
    FOREIGN KEY (coder_id, family_id) REFERENCES coder (id, family_id) ON DELETE CASCADE
) STRICT, WITHOUT ROWID;

-- DoubleCoder::CoderConfig_t. Either literal values or taken from a range set
-- (element i of the 'range' axis uses range i; no axis = range 0).
CREATE TABLE coder_double (
    coder_id     INTEGER PRIMARY KEY,
    family_id    TEXT NOT NULL DEFAULT 'double' CHECK (family_id = 'double'),
    range_set_id INTEGER REFERENCES range_set (id),
    resolution   REAL CHECK (resolution <> 0),   -- negative = inverted scale
    min_value    REAL,
    max_value    REAL,
    CHECK (CASE WHEN range_set_id IS NULL
                THEN resolution IS NOT NULL AND min_value IS NOT NULL AND max_value IS NOT NULL
                ELSE resolution IS NULL AND min_value IS NULL AND max_value IS NULL
           END),
    FOREIGN KEY (coder_id, family_id) REFERENCES coder (id, family_id) ON DELETE CASCADE
) STRICT;

-- BoolRandomArrayCoder::addMapItem, in call order (from_value = call index).
CREATE TABLE coder_map_item (
    coder_id   INTEGER NOT NULL,
    kind_id    TEXT    NOT NULL DEFAULT 'BoolRandomArrayCoder' CHECK (kind_id = 'BoolRandomArrayCoder'),
    from_value INTEGER NOT NULL CHECK (from_value >= 0),
    to_value   INTEGER NOT NULL CHECK (to_value >= 0),
    PRIMARY KEY (coder_id, from_value),
    FOREIGN KEY (coder_id, kind_id) REFERENCES coder (id, kind_id) ON DELETE CASCADE
) STRICT, WITHOUT ROWID;

-- MultiCoder: a bool selector picks the range, a double coder with a 'range'
-- axis encodes the value. Element i of the multi = element i of its parts.
CREATE TABLE multi_coder (
    coder_id           INTEGER PRIMARY KEY,
    family_id          TEXT    NOT NULL DEFAULT 'multi'  CHECK (family_id = 'multi'),
    selector_coder_id  INTEGER NOT NULL UNIQUE,
    selector_family_id TEXT    NOT NULL DEFAULT 'bool'   CHECK (selector_family_id = 'bool'),
    value_coder_id     INTEGER NOT NULL UNIQUE,
    value_family_id    TEXT    NOT NULL DEFAULT 'double' CHECK (value_family_id = 'double'),
    FOREIGN KEY (coder_id, family_id)                   REFERENCES coder (id, family_id) ON DELETE CASCADE,
    FOREIGN KEY (selector_coder_id, selector_family_id) REFERENCES coder (id, family_id),
    FOREIGN KEY (value_coder_id, value_family_id)       REFERENCES coder (id, family_id)
) STRICT;

-- thresholdVector: values below threshold[i] (and above the previous ones) use range i.
CREATE TABLE multi_coder_threshold (
    coder_id  INTEGER NOT NULL REFERENCES multi_coder (coder_id) ON DELETE CASCADE,
    range_idx INTEGER NOT NULL CHECK (range_idx >= 0),
    threshold REAL    NOT NULL,
    PRIMARY KEY (coder_id, range_idx)
) STRICT, WITHOUT ROWID;

-- =============================================================================
--  6. Views
-- =============================================================================

-- Detection: every tuple with its definition, firmware as a display string.
CREATE VIEW v_device_identity AS
SELECT i.id AS identity_id, i.transport_id, i.family_code, f.name AS family_name,
       i.subversion_code, s.name AS subversion_name,
       i.fw_major, i.fw_minor, i.fw_patch,
       coalesce(i.fw_major || coalesce('.' || i.fw_minor, '') || coalesce('.' || i.fw_patch, ''), '*') AS fw,
       d.id AS definition_id, d.name AS definition_name, d.cpp_class
FROM device_identity AS i
JOIN device_family AS f ON f.transport_id = i.transport_id AND f.code = i.family_code
JOIN device_subversion AS s
  ON s.transport_id = i.transport_id AND s.family_code = i.family_code AND s.code = i.subversion_code
JOIN device_definition AS d ON d.id = i.definition_id;

-- Each configuration with its sets resolved, in display order.
CREATE VIEW v_device_modality AS
SELECT m.definition_id, m.display_order, m.modality_id, cm.name, m.is_default,
       coalesce(m.channels_per_board, d.channels_per_board) AS channels_per_board,
       m.stimulus_quantity_id, sr.name AS stimulus_ranges, sf.name AS stimulus_filters,
       m.readout_quantity_id,  rr.name AS readout_ranges,  rf.name AS readout_filters
FROM device_clamping_modality AS m
JOIN clamping_modality AS cm ON cm.id = m.modality_id
JOIN device_definition AS d ON d.id = m.definition_id
LEFT JOIN range_set  AS sr ON sr.id = m.stimulus_range_set_id
LEFT JOIN filter_set AS sf ON sf.id = m.stimulus_filter_set_id
JOIN      range_set  AS rr ON rr.id = m.readout_range_set_id
LEFT JOIN filter_set AS rf ON rf.id = m.readout_filter_set_id;

-- Every range with its unit, from the quantity or the parameter.
CREATE VIEW v_range AS
SELECT rs.definition_id, rs.id AS range_set_id, rs.name AS range_set, rs.role_id, rs.quantity_id,
       rs.parameter_id, r.idx, r.label, r.min_value, r.max_value, r.step, r.prefix_exp,
       coalesce(q.unit, p.unit) AS unit
FROM range AS r
JOIN range_set AS rs ON rs.id = r.range_set_id
LEFT JOIN quantity  AS q ON q.id = rs.quantity_id
LEFT JOIN parameter AS p ON p.id = rs.parameter_id;

-- Every element of every addressable coder, with its word/bit position.
-- element is e.g. 'range=1,current_channel=17'.
CREATE VIEW v_coder_element AS
WITH RECURSIVE
    seq (n) AS (
        SELECT 0
        UNION ALL
        SELECT n + 1 FROM seq WHERE n + 1 < (SELECT coalesce(max(size), 1) FROM coder_axis)
    ),
    walk (coder_id, depth, bit_offset, element) AS (
        SELECT id, 0, 0, '' FROM coder WHERE family_id <> 'multi'
        UNION ALL
        SELECT w.coder_id, w.depth + 1, w.bit_offset + s.n * a.bit_stride,
               w.element || CASE w.depth WHEN 0 THEN '' ELSE ',' END || a.axis_kind_id || '=' || s.n
        FROM walk AS w
        JOIN coder_axis AS a ON a.coder_id = w.coder_id AND a.axis_order = w.depth
        JOIN seq AS s ON s.n < a.size
    )
SELECT c.id AS coder_id, c.definition_id, c.role_id, c.kind_id, w.element,
       (c.initial_word * 16 + c.initial_bit + w.bit_offset) / 16 AS word,
       (c.initial_word * 16 + c.initial_bit + w.bit_offset) % 16 AS bit,
       c.bits_num
FROM walk AS w
JOIN coder AS c ON c.id = w.coder_id
WHERE w.depth = (SELECT count(*) FROM coder_axis AS a WHERE a.coder_id = w.coder_id);

-- =============================================================================
--  7. Views: integrity checks (each must return no rows)
-- =============================================================================

-- Indexes must be 0..n-1, like the C++ arrays.
CREATE VIEW check_index_gaps AS
SELECT 'range' AS tbl, rs.definition_id, rs.name AS item FROM range AS r
JOIN range_set AS rs ON rs.id = r.range_set_id
GROUP BY r.range_set_id HAVING min(r.idx) <> 0 OR max(r.idx) <> count(*) - 1
UNION ALL
SELECT 'filter', fs.definition_id, fs.name FROM filter AS f
JOIN filter_set AS fs ON fs.id = f.filter_set_id
GROUP BY f.filter_set_id HAVING min(f.idx) <> 0 OR max(f.idx) <> count(*) - 1
UNION ALL
SELECT 'sampling_rate', definition_id, NULL FROM sampling_rate
GROUP BY definition_id HAVING min(idx) <> 0 OR max(idx) <> count(*) - 1
UNION ALL
SELECT 'clock_divider', definition_id, NULL FROM clock_divider
GROUP BY definition_id HAVING min(idx) <> 0 OR max(idx) <> count(*) - 1
UNION ALL
SELECT 'coder_axis', c.definition_id, c.role_id FROM coder_axis AS a
JOIN coder AS c ON c.id = a.coder_id
GROUP BY a.coder_id HAVING min(a.axis_order) <> 0 OR max(a.axis_order) <> count(*) - 1
UNION ALL
SELECT 'coder_map_item', c.definition_id, c.role_id FROM coder_map_item AS m
JOIN coder AS c ON c.id = m.coder_id
GROUP BY m.coder_id HAVING min(m.from_value) <> 0 OR max(m.from_value) <> count(*) - 1;

CREATE VIEW check_empty_set AS
SELECT 'range_set' AS tbl, definition_id, name FROM range_set AS rs
WHERE NOT EXISTS (SELECT 1 FROM range AS r WHERE r.range_set_id = rs.id)
UNION ALL
SELECT 'filter_set', definition_id, name FROM filter_set AS fs
WHERE NOT EXISTS (SELECT 1 FROM filter AS f WHERE f.filter_set_id = fs.id);

CREATE VIEW check_missing_default_modality AS
SELECT definition_id FROM device_clamping_modality
GROUP BY definition_id HAVING sum(is_default) = 0;

CREATE VIEW check_missing_default_sampling_rate AS
SELECT definition_id FROM sampling_rate GROUP BY definition_id HAVING sum(is_default) = 0;

CREATE VIEW check_double_coder_params AS
SELECT c.definition_id, c.role_id, 'no parameters' AS problem FROM coder AS c
LEFT JOIN coder_double AS d ON d.coder_id = c.id
WHERE c.family_id = 'double' AND d.coder_id IS NULL
UNION ALL
SELECT c.definition_id, c.role_id, 'range set of another device' FROM coder AS c
JOIN coder_double AS d ON d.coder_id = c.id
JOIN range_set AS rs ON rs.id = d.range_set_id
WHERE rs.definition_id <> c.definition_id;

CREATE VIEW check_random_coder_map AS
SELECT c.definition_id, c.role_id FROM coder AS c
WHERE c.kind_id = 'BoolRandomArrayCoder'
  AND NOT EXISTS (SELECT 1 FROM coder_map_item AS m WHERE m.coder_id = c.id);

-- Axis sizes must match what the device actually has.
CREATE VIEW check_coder_axis_size AS
SELECT c.definition_id, c.role_id, a.axis_kind_id, a.size,
       CASE a.axis_kind_id
           WHEN 'current_channel' THEN dev.channels
           WHEN 'voltage_channel' THEN dev.channels
           WHEN 'board'           THEN dev.boards
           WHEN 'range'           THEN (SELECT count(*) FROM range AS r WHERE r.range_set_id = d.range_set_id)
       END AS expected
FROM coder_axis AS a
JOIN coder AS c ON c.id = a.coder_id
JOIN device_definition AS dev ON dev.id = c.definition_id
LEFT JOIN coder_double AS d ON d.coder_id = c.id
WHERE a.axis_kind_id IN ('current_channel', 'voltage_channel', 'board', 'range')
  AND a.size IS NOT expected;

CREATE VIEW check_multi_coder AS
SELECT m.coder_id, 'parts on another device' AS problem
FROM multi_coder AS m
JOIN coder AS c ON c.id = m.coder_id
JOIN coder AS s ON s.id = m.selector_coder_id
JOIN coder AS v ON v.id = m.value_coder_id
WHERE s.definition_id <> c.definition_id OR v.definition_id <> c.definition_id
UNION ALL
SELECT m.coder_id, 'value coder has no range axis'
FROM multi_coder AS m
WHERE NOT EXISTS (SELECT 1 FROM coder_axis AS a
                  WHERE a.coder_id = m.value_coder_id AND a.axis_kind_id = 'range')
UNION ALL
SELECT m.coder_id, 'thresholds must be ranges - 1'
FROM multi_coder AS m
JOIN coder_axis AS a ON a.coder_id = m.value_coder_id AND a.axis_kind_id = 'range'
WHERE (SELECT count(*) FROM multi_coder_threshold AS t WHERE t.coder_id = m.coder_id) <> a.size - 1;

-- Two different coders of the same device writing the same bit. Elements of
-- one coder may share bits on purpose (range axis with stride 0).
CREATE VIEW check_coder_overlap AS
WITH RECURSIVE
    bit_seq (n) AS (SELECT 0 UNION ALL SELECT n + 1 FROM bit_seq WHERE n < 63),
    bits AS (
        SELECT e.definition_id, e.coder_id, e.role_id, e.word * 16 + e.bit + b.n AS abs_bit
        FROM v_coder_element AS e
        JOIN bit_seq AS b ON b.n < e.bits_num
    )
SELECT definition_id, abs_bit / 16 AS word, abs_bit % 16 AS bit,
       group_concat(DISTINCT role_id) AS roles
FROM bits
GROUP BY definition_id, abs_bit
HAVING count(DISTINCT coder_id) > 1;

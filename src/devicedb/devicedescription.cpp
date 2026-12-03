#include "devicedescription.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <stdexcept>
#include <utility>

#include "sqlite3.h"

namespace devicedb {

namespace {

/* ------------------------------------------------------------------------------------------------------------ */
/*  A minimal, read-only SQLite layer                                                                          */
/* ------------------------------------------------------------------------------------------------------------ */

using Connection = std::unique_ptr <sqlite3, decltype(&sqlite3_close)>;

[[noreturn]] void fail(sqlite3 *db, const std::string &what) {
    throw std::runtime_error("device database: " + what + ": " + (db ? sqlite3_errmsg(db) : "out of memory"));
}

Connection open() {
    sqlite3 *raw = nullptr;
    const int result = sqlite3_open_v2(":memory:", &raw, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    Connection db(raw, &sqlite3_close);
    if (result != SQLITE_OK) {
        fail(raw, "open");
    }
    return db;
}

void exec(sqlite3 *db, const std::string &sql, const std::string &what) {
    if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr) != SQLITE_OK) {
        fail(db, what);
    }
}

/*! The current row of a statement */
class Row {
public:
    explicit Row(sqlite3_stmt *statement) : statement(statement) {}

    bool isNull(int column) const { return sqlite3_column_type(statement, column) == SQLITE_NULL; }
    double real(int column) const { return sqlite3_column_double(statement, column); }
    int64_t integer(int column) const { return sqlite3_column_int64(statement, column); }
    std::string text(int column) const {
        const auto *chars = sqlite3_column_text(statement, column);
        return chars ? reinterpret_cast <const char *> (chars) : "";
    }
    template <typename T>
    std::optional <T> optional(int column) const {
        return isNull(column) ? std::nullopt : std::optional <T> (static_cast <T> (integer(column)));
    }

private:
    sqlite3_stmt *statement;
};

void bind(sqlite3 *db, sqlite3_stmt *statement, int index, int64_t value) {
    if (sqlite3_bind_int64(statement, index, value) != SQLITE_OK) {
        fail(db, "bind");
    }
}

void bind(sqlite3 *db, sqlite3_stmt *statement, int index, const std::string &value) {
    if (sqlite3_bind_text(statement, index, value.c_str(), -1, SQLITE_TRANSIENT) != SQLITE_OK) {
        fail(db, "bind");
    }
}

/*! Runs \p sql with \p params and maps every row with \p map */
template <typename Map, typename... Params>
auto rows(sqlite3 *db, const char *sql, Map &&map, const Params &...params) {
    using Value = decltype(map(std::declval <const Row &> ()));
    sqlite3_stmt *raw = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &raw, nullptr) != SQLITE_OK) {
        fail(db, std::string("prepare ") + sql);
    }
    std::unique_ptr <sqlite3_stmt, decltype(&sqlite3_finalize)> statement(raw, &sqlite3_finalize);
    int index = 0;
    (bind(db, raw, ++index, params), ...);

    std::vector <Value> values;
    int result;
    while ((result = sqlite3_step(raw)) == SQLITE_ROW) {
        values.push_back(map(Row(raw)));
    }
    if (result != SQLITE_DONE) {
        fail(db, std::string("step ") + sql);
    }
    return values;
}

/* ------------------------------------------------------------------------------------------------------------ */
/*  Database values -> library types                                                                           */
/* ------------------------------------------------------------------------------------------------------------ */

UnitPfx_t prefix(int64_t exponent) {
    if (exponent % 3 != 0 || exponent < -15 || exponent > 15) {
        throw std::runtime_error("device database: unsupported prefix exponent " + std::to_string(exponent));
    }
    return static_cast <UnitPfx_t> (exponent/3+UnitPfxNone);
}

ClampingModality_t clampingModality(const std::string &cppName) {
    static const std::map <std::string, ClampingModality_t> modalities = {
        {"VOLTAGE_CLAMP", VOLTAGE_CLAMP},
        {"ZERO_CURRENT_CLAMP", ZERO_CURRENT_CLAMP},
        {"CURRENT_CLAMP", CURRENT_CLAMP},
        {"DYNAMIC_CLAMP", DYNAMIC_CLAMP},
    };
    const auto it = modalities.find(cppName);
    if (it == modalities.end()) {
        throw std::runtime_error("device database: clamping modality " + cppName + " has no ClampingModality_t");
    }
    return it->second;
}

std::vector <RangedMeasurement_t> ranges(sqlite3 *db, int64_t rangeSetId) {
    return rows(db, "SELECT min_value, max_value, step, prefix_exp, unit FROM v_range WHERE range_set_id = ? ORDER BY idx",
                [] (const Row &r) {
        return RangedMeasurement_t{r.real(0), r.real(1), r.real(2), prefix(r.integer(3)), r.text(4)};
    }, rangeSetId);
}

std::vector <Measurement_t> filters(sqlite3 *db, int64_t filterSetId) {
    return rows(db, "SELECT value, prefix_exp FROM filter WHERE filter_set_id = ? ORDER BY idx",
                [] (const Row &r) {
        return Measurement_t{r.real(0), prefix(r.integer(1)), "Hz"};
    }, filterSetId);
}

std::map <uint16_t, uint16_t> adcFilterMap(sqlite3 *db, int64_t filterSetId) {
    const auto pairs = rows(db, "SELECT sampling_rate_idx, filter_idx FROM adc_filter_map WHERE filter_set_id = ?",
                            [] (const Row &r) {
        /*! NULL = no filter, stored as -1 in an uint16_t by the hand-written constructors */
        return std::pair <uint16_t, uint16_t> (r.integer(0), r.isNull(1) ? 0xFFFF : r.integer(1));
    }, filterSetId);
    return {pairs.begin(), pairs.end()};
}

SignalPath signalPath(sqlite3 *db, int64_t rangeSetId, int64_t defaultRange,
                      std::optional <int64_t> filterSetId, std::optional <int64_t> defaultFilter) {
    SignalPath path;
    path.ranges = ranges(db, rangeSetId);
    path.defaultRange = defaultRange;
    if (filterSetId) {
        path.filters = filters(db, *filterSetId);
        path.defaultFilter = *defaultFilter;
        path.adcFilterMap = adcFilterMap(db, *filterSetId);
    }
    return path;
}

std::vector <ClampingConfiguration> clampingConfigurations(sqlite3 *db, int64_t definitionId) {
    return rows(db, R"sql(
        SELECT cm.cpp_name, m.is_default,
               m.stimulus_range_set_id, m.stimulus_default_range, m.stimulus_filter_set_id, m.stimulus_default_filter,
               m.readout_range_set_id, m.readout_default_range, m.readout_filter_set_id, m.readout_default_filter
        FROM device_clamping_modality AS m
        JOIN clamping_modality AS cm ON cm.id = m.modality_id
        WHERE m.definition_id = ?
        ORDER BY m.display_order)sql", [db] (const Row &r) {
        ClampingConfiguration configuration;
        configuration.modality = clampingModality(r.text(0));
        configuration.isDefault = r.integer(1) != 0;
        if (!r.isNull(2)) {
            configuration.stimulus = signalPath(db, r.integer(2), r.integer(3),
                                                r.optional <int64_t> (4), r.optional <int64_t> (5));
        }
        configuration.readout = signalPath(db, r.integer(6), r.integer(7),
                                           r.optional <int64_t> (8), r.optional <int64_t> (9));
        return configuration;
    }, definitionId);
}

std::vector <DoubleScale> scales(sqlite3 *db, const Row &r) {
    if (!r.isNull(6)) {
        std::vector <DoubleScale> scales;
        for (const auto &range : ranges(db, r.integer(6))) {
            scales.push_back({range.step, range.min, range.max});
        }
        return scales;
    }
    if (!r.isNull(7)) {
        return {{r.real(7), r.real(8), r.real(9)}};
    }
    return {};
}

std::vector <CoderSpec> coders(sqlite3 *db, int64_t definitionId) {
    return rows(db, R"sql(
        SELECT c.id, c.role_id, c.kind_id, c.initial_word, c.initial_bit, c.bits_num,
               d.range_set_id, d.resolution, d.min_value, d.max_value
        FROM coder AS c
        LEFT JOIN coder_double AS d ON d.coder_id = c.id
        WHERE c.definition_id = ? AND c.family_id <> 'multi'
        ORDER BY c.id)sql", [db] (const Row &r) {
        CoderSpec spec;
        spec.role = r.text(1);
        spec.kind = r.text(2);
        spec.initialWord = r.integer(3);
        spec.initialBit = r.integer(4);
        spec.bitsNum = r.integer(5);
        spec.axes = rows(db, "SELECT axis_kind_id, size, bit_stride FROM coder_axis WHERE coder_id = ? ORDER BY axis_order",
                         [] (const Row &a) {
            return CoderAxis{a.text(0), static_cast <uint32_t> (a.integer(1)), static_cast <uint32_t> (a.integer(2))};
        }, r.integer(0));
        spec.scales = scales(db, r);
        spec.map = rows(db, "SELECT to_value FROM coder_map_item WHERE coder_id = ? ORDER BY from_value",
                        [] (const Row &m) { return static_cast <uint64_t> (m.integer(0)); }, r.integer(0));
        return spec;
    }, definitionId);
}

std::vector <MultiCoderSpec> multiCoders(sqlite3 *db, int64_t definitionId) {
    return rows(db, R"sql(
        SELECT m.coder_id, c.role_id, s.role_id, v.role_id
        FROM multi_coder AS m
        JOIN coder AS c ON c.id = m.coder_id
        JOIN coder AS s ON s.id = m.selector_coder_id
        JOIN coder AS v ON v.id = m.value_coder_id
        WHERE c.definition_id = ?
        ORDER BY c.id)sql", [db] (const Row &r) {
        return MultiCoderSpec{r.text(1), r.text(2), r.text(3),
            rows(db, "SELECT threshold FROM multi_coder_threshold WHERE coder_id = ? ORDER BY range_idx",
                 [] (const Row &t) { return t.real(0); }, r.integer(0))};
    }, definitionId);
}

std::string lowercase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [] (unsigned char c) { return std::tolower(c); });
    return text;
}

}

DeviceDescription load(const std::string &cppClass) {
    const auto &sql = embeddedSql();
    const auto script = sql.devices.find(lowercase(cppClass));
    if (script == sql.devices.end()) {
        throw std::runtime_error("device database: no data for " + cppClass);
    }

    const Connection connection = open();
    sqlite3 *db = connection.get();
    exec(db, "PRAGMA foreign_keys = ON;", "foreign keys");
    exec(db, sql.schema, "schema");
    exec(db, script->second, cppClass);

    const auto definitions = rows(db, "SELECT id, name, boards, channels_per_board FROM device_definition WHERE cpp_class = ?",
                                  [] (const Row &r) {
        return std::pair <int64_t, DeviceDescription> (r.integer(0), {r.text(1), static_cast <uint16_t> (r.integer(2)),
                                                                     static_cast <uint16_t> (r.integer(3))});
    }, cppClass);
    if (definitions.size() != 1) {
        throw std::runtime_error("device database: " + cppClass + " is defined " + std::to_string(definitions.size()) + " times");
    }
    auto [id, device] = definitions.front();

    device.clampingConfigurations = clampingConfigurations(db, id);

    for (const auto &[setId, parameter] : rows(db, "SELECT id, parameter_id FROM range_set WHERE definition_id = ? AND parameter_id IS NOT NULL",
                                               [] (const Row &r) { return std::pair <int64_t, std::string> (r.integer(0), r.text(1)); }, id)) {
        device.parameterRanges[parameter] = ranges(db, setId);
    }

    const auto samplingRates = rows(db, R"sql(
        SELECT value, prefix_exp, integration_step, integration_prefix_exp, coalesce(sampling_mode, clock_divider_idx), is_default
        FROM sampling_rate WHERE definition_id = ? ORDER BY idx)sql", [] (const Row &r) {
        return std::pair <SamplingRate, bool> ({{r.real(0), prefix(r.integer(1)), "Hz"},
                                                {r.real(2), prefix(r.integer(3)), "s"},
                                                static_cast <uint32_t> (r.integer(4))}, r.integer(5) != 0);
    }, id);
    for (const auto &[rate, isDefault] : samplingRates) {
        if (isDefault) {
            device.defaultSamplingRate = device.samplingRates.size();
        }
        device.samplingRates.push_back(rate);
    }

    device.clockDividers = rows(db, "SELECT divider FROM clock_divider WHERE definition_id = ? ORDER BY idx",
                                [] (const Row &r) { return static_cast <uint32_t> (r.integer(0)); }, id);

    device.coders = coders(db, id);
    device.multiCoders = multiCoders(db, id);
    return device;
}

}

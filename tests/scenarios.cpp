/*! The scenario corpus (PLAN.md, Phase 0): every part of the public API that encodes device data,
 *  driven with values taken from the device's own features, including boundaries and invalid values. */
#include "scenarios.h"

#include <algorithm>
#include <cstdio>
#include <numeric>
#include <cmath>
#include <optional>
#include <tuple>

#include "childprocess.h"
#include "deviceinspector.h"

#include <csignal>
#include <sys/wait.h>
#include <unistd.h>

/* ---------------------------------------------------------------------------------------------------------------- */
/*  Recorder                                                                                                       */
/* ---------------------------------------------------------------------------------------------------------------- */

namespace {
constexpr unsigned kIsolatedTimeoutSeconds = 10;
constexpr int kThrew = 3; /*!< Exit status of an isolated call that threw */
}

Recorder::Recorder(MessageDispatcher &device, Sink sink) : device(device), sink(std::move(sink)) {}

void Recorder::add(const std::string &line) {
    lines.push_back(line);
    sink(line + "\n");
}

void Recorder::call(const std::string &description, ErrorCodes_t result) {
    char code[16];
    std::snprintf(code, sizeof(code), "0x%08X", static_cast <unsigned> (result));
    add(description + " -> " + code);
    for (auto &message : DeviceInspector::drainMessages(device)) {
        add("  " + message);
    }
}

void Recorder::isolated(const std::string &description, const std::function <ErrorCodes_t()> &invoke) {
    int fds[2];
    if (pipe(fds) != 0) {
        add(description + " -> <pipe failed>");
        return;
    }
    std::fflush(nullptr); /*!< Unflushed output would be printed twice, by the parent and by the child */
    const pid_t pid = fork();
    if (pid == 0) {
        close(fds[0]);
        Recorder child(device, [fd = fds[1]](const std::string &line) {
            for (size_t written = 0; written < line.size(); ) {
                const ssize_t n = write(fd, line.data() + written, line.size() - written);
                if (n <= 0) {
                    return;
                }
                written += static_cast <size_t> (n);
            }
        });
        alarm(kIsolatedTimeoutSeconds);
        try {
            child.call(description, invoke());
        } catch (...) {
            close(fds[1]);
            _exit(kThrew);
        }
        close(fds[1]);
        endChildProcess();
    }
    close(fds[1]);
    std::string text;
    char buffer[65536];
    for (ssize_t n; (n = read(fds[0], buffer, sizeof(buffer))) > 0; ) {
        text.append(buffer, static_cast <size_t> (n));
    }
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM) {
        text += description + " -> <timeout>\n";
    } else if (WIFSIGNALED(status) || (WIFEXITED(status) && WEXITSTATUS(status) == kThrew)) {
        /*! Which signal or exception depends on the memory layout when the failure is undefined behaviour */
        text += description + " -> <aborted: the original code crashed or threw>\n";
    }
    for (size_t start = 0, end; start < text.size(); start = end + 1) {
        end = text.find('\n', start);
        add("[isolated] " + text.substr(start, end - start));
    }
}

void Recorder::get(const std::string &description, ErrorCodes_t result, const std::string &value) {
    char code[16];
    std::snprintf(code, sizeof(code), "0x%08X", static_cast <unsigned> (result));
    add(description + " -> " + code + " = " + value);
    for (auto &message : DeviceInspector::drainMessages(device)) {
        add("  " + message);
    }
}

void Recorder::note(const std::string &text) {
    add("# " + text);
}

std::string Recorder::text() const {
    return std::accumulate(lines.begin(), lines.end(), std::string(),
                           [](std::string all, const std::string &line) { return std::move(all) + line + "\n"; });
}

namespace {

/* ---------------------------------------------------------------------------------------------------------------- */
/*  Values -> text                                                                                                 */
/* ---------------------------------------------------------------------------------------------------------------- */

std::string str(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.17g", value);
    return buffer;
}

std::string str(const Measurement_t &m) {
    return str(m.value) + "[" + std::to_string(m.prefix) + "]" + m.unit;
}

std::string str(bool value) { return value ? "true" : "false"; }

std::string str(const RangedMeasurement_t &r) {
    return "[" + str(r.min) + ", " + str(r.max) + ", step " + str(r.step) + "][" + std::to_string(r.prefix) + "]" + r.unit;
}

std::string str(const std::string &text) { return "\"" + text + "\""; }

template <typename T>
std::string str(const std::vector <T> &values) {
    std::string text;
    for (const auto &v : values) {
        if constexpr (std::is_integral_v <T> && !std::is_same_v <T, bool>) {
            text += (text.empty() ? "" : ",") + std::to_string(v);
        } else {
            text += (text.empty() ? "" : ",") + str(static_cast <T> (v));
        }
    }
    return "{" + text + "}";
}

/* ---------------------------------------------------------------------------------------------------------------- */
/*  Values derived from the device's features                                                                     */
/* ---------------------------------------------------------------------------------------------------------------- */

Measurement_t measurement(double value, const RangedMeasurement_t &r) {
    return {value, r.prefix, r.unit};
}

/*! A probe value and whether the API should accept it */
struct Probe {
    Measurement_t value;
    bool valid;
};

/*! min, max, zero, one step, and a value well outside the range */
std::vector <Probe> probes(const RangedMeasurement_t &r) {
    return {{measurement(r.min, r), true}, {measurement(r.max, r), true}, {measurement(0.0, r), true},
            {measurement(r.step, r), true}, {measurement(r.max + 10.0 * std::max(r.step, 1.0) + 1.0, r), false}};
}

/*! True if `probe` runs to completion in a child process (some getters of the original code crash for features
 *  a device lacks; the scenario then records that and skips what depends on it). */
bool survives(const std::function <void()> &probe) {
    std::fflush(nullptr);
    const pid_t pid = fork();
    if (pid == 0) {
        alarm(kIsolatedTimeoutSeconds);
        try {
            probe();
        } catch (...) {
            _exit(1);
        }
        endChildProcess();
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/*! Valid input is called normally; invalid input runs isolated, since the original code may not survive it */
void attempt(Recorder &r, bool valid, const std::string &description, const std::function <ErrorCodes_t()> &invoke) {
    if (valid) {
        r.call(description, invoke());
    } else {
        r.isolated(description, invoke);
    }
}

uint16_t channelCount(MessageDispatcher &d) {
    uint16_t voltage = 0, current = 0;
    d.getChannelNumberFeatures(voltage, current);
    return std::max(voltage, current);
}

uint16_t boardCount(MessageDispatcher &d) {
    uint16_t boards = 0;
    d.getBoardsNumberFeatures(boards);
    return boards;
}

std::vector <uint16_t> allOf(uint16_t count) {
    std::vector <uint16_t> indexes(count);
    std::iota(indexes.begin(), indexes.end(), 0);
    return indexes;
}

struct Selection {
    std::vector <uint16_t> channels;
    bool valid;
};

/*! Channel selections: none, first, last, all, a pair across a group-of-4 boundary, and one past the end (invalid) */
std::vector <Selection> channelSelections(MessageDispatcher &d) {
    const uint16_t n = channelCount(d);
    if (n == 0) {
        return {{{0}, false}};
    }
    std::vector <Selection> selections {{{}, true}, {{0}, true}, {{static_cast <uint16_t> (n - 1)}, true}, {allOf(n), true}};
    if (n > 4) {
        selections.push_back({{3, 4}, true});
    }
    selections.push_back({{n}, false});
    return selections;
}

template <typename T>
std::vector <T> repeat(const T &value, size_t count) {
    return std::vector <T> (count, value);
}

std::vector <RangedMeasurement_t> vcVoltageRanges(MessageDispatcher &d) {
    std::vector <RangedMeasurement_t> ranges;
    uint16_t def = 0;
    d.getVCVoltageRanges(ranges, def);
    return ranges;
}

std::vector <RangedMeasurement_t> vcCurrentRanges(MessageDispatcher &d) {
    std::vector <RangedMeasurement_t> ranges;
    uint16_t def = 0;
    d.getVCCurrentRanges(ranges, def);
    return ranges;
}

std::vector <RangedMeasurement_t> ccCurrentRanges(MessageDispatcher &d) {
    std::vector <RangedMeasurement_t> ranges;
    uint16_t def = 0;
    d.getCCCurrentRanges(ranges, def);
    return ranges;
}

std::vector <RangedMeasurement_t> ccVoltageRanges(MessageDispatcher &d) {
    std::vector <RangedMeasurement_t> ranges;
    uint16_t def = 0;
    d.getCCVoltageRanges(ranges, def);
    return ranges;
}

std::vector <ClampingModality_t> modalities(MessageDispatcher &d) {
    std::vector <ClampingModality_t> list;
    d.getClampingModalitiesFeatures(list);
    return list;
}

/*! Index of a clamping modality in the device's list, if the device has it */
std::optional <uint32_t> modalityIndex(MessageDispatcher &d, ClampingModality_t wanted) {
    const auto list = modalities(d);
    const auto it = std::find(list.begin(), list.end(), wanted);
    return it == list.end() ? std::nullopt : std::optional <uint32_t> (it - list.begin());
}

/* ---------------------------------------------------------------------------------------------------------------- */
/*  Scenarios                                                                                                      */
/* ---------------------------------------------------------------------------------------------------------------- */

void ranges(Recorder &r) {
    auto &d = r.device;
    const auto sweep = [&](const std::string &name, size_t count, auto set) {
        for (uint16_t i = 0; i <= count; i++) { /*!< one past the end on purpose */
            attempt(r, i < count, name + "(" + std::to_string(i) + ", true)", [&, i] { return set(i); });
        }
    };
    sweep("setVCCurrentRange", vcCurrentRanges(d).size(), [&](uint16_t i) { return d.setVCCurrentRange(i, true); });
    sweep("setVCVoltageRange", vcVoltageRanges(d).size(), [&](uint16_t i) { return d.setVCVoltageRange(i, true); });
    sweep("setCCCurrentRange", ccCurrentRanges(d).size(), [&](uint16_t i) { return d.setCCCurrentRange(i, true); });
    sweep("setCCVoltageRange", ccVoltageRanges(d).size(), [&](uint16_t i) { return d.setCCVoltageRange(i, true); });
    std::vector <RangedMeasurement_t> lj;
    d.getLiquidJunctionRangesFeatures(lj);
    sweep("setLiquidJunctionRange", lj.size(), [&](uint16_t i) { return d.setLiquidJunctionRange(i); });
}

void sampling(Recorder &r) {
    auto &d = r.device;
    std::vector <Measurement_t> rates;
    d.getSamplingRatesFeatures(rates);
    for (uint16_t i = 0; i <= rates.size(); i++) {
        attempt(r, i < rates.size(), "setSamplingRate(" + std::to_string(i) + ", true)", [&, i] { return d.setSamplingRate(i, true); });
    }
    std::vector <uint32_t> dividers;
    d.getClockDividers(dividers);
    for (uint16_t i = 0; i <= dividers.size(); i++) {
        attempt(r, i < dividers.size(), "setClockDiv(" + std::to_string(i) + ", true)", [&, i] { return d.setClockDiv(i, true); });
    }
    for (uint16_t i = 0; i < 4; i++) {
        attempt(r, false, "setVoltageStimulusLpf(" + std::to_string(i) + ", true)", [&, i] { return d.setVoltageStimulusLpf(i, true); });
        attempt(r, false, "setCurrentStimulusLpf(" + std::to_string(i) + ", true)", [&, i] { return d.setCurrentStimulusLpf(i, true); });
    }
    r.call("setAdcFilter(true)", d.setAdcFilter(true));
}

void clampingModalities(Recorder &r) {
    auto &d = r.device;
    const auto n = static_cast <uint32_t> (modalities(d).size());
    for (uint32_t from = 0; from < n; from++) {
        for (uint32_t to = 0; to < n; to++) {
            r.call("setClampingModality(" + std::to_string(from) + ", true, true)", d.setClampingModality(from, true, true));
            r.call("setClampingModality(" + std::to_string(to) + ", true, true)", d.setClampingModality(to, true, true));
        }
    }
    attempt(r, false, "setClampingModality(" + std::to_string(n) + ", true, true)", [&] { return d.setClampingModality(n, true, true); });
}

/*! A per-channel setter with Measurement_t values, probed on every channel selection */
template <typename Set>
void perChannel(Recorder &r, const std::string &name, const RangedMeasurement_t &range, Set set) {
    for (const auto &[channels, validChannels] : channelSelections(r.device)) {
        for (const auto &[value, validValue] : probes(range)) {
            const auto values = repeat(value, channels.size());
            attempt(r, validChannels && validValue, name + "(" + str(channels) + ", " + str(values) + ", true)",
                    [&] { return set(channels, values); });
        }
    }
}

void voltageTuners(Recorder &r) {
    auto &d = r.device;
    const auto vc = modalityIndex(d, VOLTAGE_CLAMP);
    if (vc) {
        r.call("setClampingModality(VOLTAGE_CLAMP)", d.setClampingModality(*vc, true, true));
    }
    const auto ranges = vcVoltageRanges(d);
    for (uint16_t i = 0; i < ranges.size(); i++) {
        r.call("setVCVoltageRange(" + std::to_string(i) + ", true)", d.setVCVoltageRange(i, true));
        perChannel(r, "setVoltageHoldTuner", ranges[i], [&](auto c, auto v) { return d.setVoltageHoldTuner(c, v, true); });
        perChannel(r, "setVoltageHalf", ranges[i], [&](auto c, auto v) { return d.setVoltageHalf(c, v, true); });
        perChannel(r, "setLiquidJunctionVoltage", ranges[i], [&](auto c, auto v) { return d.setLiquidJunctionVoltage(c, v, true); });
    }
    std::vector <RangedMeasurement_t> rampRanges;
    RangedMeasurement_t duration;
    if (d.getVoltageRampTunerFeatures(rampRanges, duration) == Success && !rampRanges.empty()) {
        for (const auto &[channels, valid] : channelSelections(d)) {
            const auto v0 = repeat(measurement(rampRanges[0].min, rampRanges[0]), channels.size());
            const auto v1 = repeat(measurement(rampRanges[0].max, rampRanges[0]), channels.size());
            const auto t = repeat(measurement(duration.max, duration), channels.size());
            attempt(r, valid, "setVoltageRampTuner(" + str(channels) + ", " + str(v0) + ", " + str(v1) + ", " + str(t) + ", true)",
                    [&] { return d.setVoltageRampTuner(channels, v0, v1, t, true); });
        }
    }
}

void currentTuners(Recorder &r) {
    auto &d = r.device;
    const auto cc = modalityIndex(d, CURRENT_CLAMP);
    if (!cc) {
        r.note("no CURRENT_CLAMP modality");
    } else {
        r.call("setClampingModality(CURRENT_CLAMP)", d.setClampingModality(*cc, true, true));
    }
    const auto ranges = ccCurrentRanges(d);
    for (uint16_t i = 0; i < ranges.size(); i++) {
        r.call("setCCCurrentRange(" + std::to_string(i) + ", true)", d.setCCCurrentRange(i, true));
        perChannel(r, "setCurrentHoldTuner", ranges[i], [&](auto c, auto v) { return d.setCurrentHoldTuner(c, v, true); });
        perChannel(r, "setCurrentHalf", ranges[i], [&](auto c, auto v) { return d.setCurrentHalf(c, v, true); });
    }
}

/*! One protocol of every item type, at the first and the last item slot, with a loop and digital outputs */
template <typename Structure, typename Step, typename Ramp, typename Sin>
void protocolSet(Recorder &r, const RangedMeasurement_t &range, const std::string &kind,
                 Structure structure, Step step, Ramp ramp, Sin sin) {
    auto &d = r.device;
    uint32_t maxItems = 0;
    d.getMaxProtocolItemsFeature(maxItems);
    RangedMeasurement_t time, frequency;
    d.getTimeProtocolRangeFeature(time);
    d.getFrequencyProtocolRangeFeature(frequency);
    const auto last = static_cast <uint16_t> (maxItems > 0 ? maxItems - 1 : 0);
    const auto v = [&](double x) { return measurement(x, range); };
    const auto t = [&](double x) { return measurement(x, time); };
    const auto f = [&](double x) { return measurement(x, frequency); };
    const double tMid = std::max(time.step * 1000.0, time.step);

    for (const uint16_t at : {static_cast <uint16_t> (0), last}) {
        const auto next = static_cast <uint16_t> (at + 1);
        r.call(kind + "Structure(7, " + std::to_string(at + 1) + ", 3, max)", structure(7, at + 1, 3, v(range.max)));
        r.call(kind + "Step(" + std::to_string(at) + ", loop, steps, min, step, time, digital {0,2})",
               step(at, next, 2, true, v(range.min), v(range.step), t(tMid), t(time.step), true, std::vector <uint16_t> {0, 2}));
        r.call(kind + "Ramp(" + std::to_string(at) + ", max to min)",
               ramp(at, next, 1, false, v(range.max), v(-range.step), v(range.min), v(range.step), t(tMid), t(0.0), false, std::vector <uint16_t> {}));
        r.call(kind + "Sin(" + std::to_string(at) + ", offset 0, amplitude max/2, frequency max)",
               sin(at, next, 1, false, v(0.0), v(0.0), v(range.max / 2.0), v(range.step), f(frequency.max), f(0.0), false, std::vector <uint16_t> {}));
    }
    attempt(r, false, kind + "Step(" + std::to_string(maxItems) + ", out of range item)", [&] {
        return step(static_cast <uint16_t> (maxItems), 0, 1, false, v(0.0), v(0.0), t(tMid), t(0.0), false, std::vector <uint16_t> {});
    });
    attempt(r, false, kind + "Step(0, value out of range)", [&] {
        return step(0, 1, 1, false, v(range.max + range.step * 10.0 + 1.0), v(0.0), t(tMid), t(0.0), false, std::vector <uint16_t> {});
    });
    r.call("startProtocol()", d.startProtocol());
    r.call("startProtocol() again", d.startProtocol());
    r.call("stopProtocol()", d.stopProtocol());
}

void voltageProtocols(Recorder &r) {
    auto &d = r.device;
    if (const auto vc = modalityIndex(d, VOLTAGE_CLAMP)) {
        r.call("setClampingModality(VOLTAGE_CLAMP)", d.setClampingModality(*vc, true, true));
    }
    const auto ranges = vcVoltageRanges(d);
    for (uint16_t i = 0; i < ranges.size(); i++) {
        r.call("setVCVoltageRange(" + std::to_string(i) + ", true)", d.setVCVoltageRange(i, true));
        protocolSet(r, ranges[i], "setVoltageProtocol",
            [&](uint16_t id, uint16_t items, uint16_t sweeps, Measurement_t rest) { return d.setVoltageProtocolStructure(id, items, sweeps, rest, true); },
            [&](auto... a) { return d.setVoltageProtocolStep(a...); },
            [&](auto... a) { return d.setVoltageProtocolRamp(a...); },
            [&](auto... a) { return d.setVoltageProtocolSin(a...); });
    }
}

void currentProtocols(Recorder &r) {
    auto &d = r.device;
    const auto cc = modalityIndex(d, CURRENT_CLAMP);
    if (!cc) {
        r.note("no CURRENT_CLAMP modality");
        return;
    }
    r.call("setClampingModality(CURRENT_CLAMP)", d.setClampingModality(*cc, true, true));
    const auto ranges = ccCurrentRanges(d);
    for (uint16_t i = 0; i < ranges.size(); i++) {
        r.call("setCCCurrentRange(" + std::to_string(i) + ", true)", d.setCCCurrentRange(i, true));
        protocolSet(r, ranges[i], "setCurrentProtocol",
            [&](uint16_t id, uint16_t items, uint16_t sweeps, Measurement_t rest) { return d.setCurrentProtocolStructure(id, items, sweeps, rest, true); },
            [&](auto... a) { return d.setCurrentProtocolStep(a...); },
            [&](auto... a) { return d.setCurrentProtocolRamp(a...); },
            [&](auto... a) { return d.setCurrentProtocolSin(a...); });
    }
}

void stateArrays(Recorder &r) {
    auto &d = r.device;
    const auto ranges = vcVoltageRanges(d);
    const RangedMeasurement_t volts = ranges.empty() ? RangedMeasurement_t() : ranges[0];
    const Measurement_t ms = {1.0, UnitPfxMilli, "s"};
    const Measurement_t nA = {1.0, UnitPfxNano, "A"};
    r.call("setStateArrayStructure(3, 0, 1 ms)", d.setStateArrayStructure(3, 0, ms));
    for (int s = 0; s < 3; s++) {
        r.call("setStateArrayState(" + std::to_string(s) + ", max, timeout, trigger, delta)",
               d.setStateArrayState(s, measurement(volts.max, volts), s % 2 == 0, ms, (s + 1) % 3, nA * -1.0, nA, (s + 2) % 3, s != 1, s == 2));
    }
    r.call("setStateArrayEnabled(0, true)", d.setStateArrayEnabled(0, true));
    r.call("setStateArrayEnabled(last, false)", d.setStateArrayEnabled(channelCount(d) - 1, false));
    attempt(r, false, "setStateArrayEnabled(past the end, true)", [&] { return d.setStateArrayEnabled(channelCount(d), true); });
    r.call("startStateArray()", d.startStateArray());
}

void compensations(Recorder &r) {
    auto &d = r.device;
    const auto all = allOf(channelCount(d));
    for (int type = 0; type < MessageDispatcher::CompensationTypesNum; type++) {
        const auto t = static_cast <MessageDispatcher::CompensationTypes_t> (type);
        for (const auto &[channels, valid] : channelSelections(d)) {
            for (const bool on : {true, false}) {
                attempt(r, valid, "enableCompensation(" + str(channels) + ", " + std::to_string(type) + ", " + str(on) + ")",
                        [&] { return d.enableCompensation(channels, t, repeat(on, channels.size()), true); });
            }
        }
        std::vector <std::string> options;
        if (!survives([&] { d.getCompOptionsFeatures(t, options); })) {
            r.note("getCompOptionsFeatures(" + std::to_string(type) + ") does not return");
            continue;
        }
        d.getCompOptionsFeatures(t, options);
        for (uint16_t o = 0; o <= options.size(); o++) {
            attempt(r, o < options.size(), "setCompOptions(all, " + std::to_string(type) + ", " + std::to_string(o) + ")",
                    [&] { return d.setCompOptions(all, t, repeat(o, all.size()), true); });
        }
    }
    for (int param = 0; param < MessageDispatcher::CompensationUserParamsNum; param++) {
        const auto p = static_cast <MessageDispatcher::CompensationUserParams_t> (param);
        /*! One compensable range per channel: the caller must size the vector (API contract of the original) */
        std::vector <RangedMeasurement_t> ranges(channelCount(d));
        double defaultValue = 0.0;
        if (!survives([&] { d.getCompFeatures(p, ranges, defaultValue); })) {
            r.note("getCompFeatures(" + std::to_string(param) + ") does not return");
            continue;
        }
        if (d.getCompFeatures(p, ranges, defaultValue) != Success) {
            r.note("compensation parameter " + std::to_string(param) + " not implemented");
        }
        for (uint16_t rangeIdx = 0; rangeIdx < 3; rangeIdx++) {
            attempt(r, false, "setCompRanges(all, " + std::to_string(param) + ", " + std::to_string(rangeIdx) + ")",
                    [&] { return d.setCompRanges(all, p, repeat(rangeIdx, all.size()), true); });
        }
        const auto range = ranges.empty() ? RangedMeasurement_t() : ranges[0];
        for (const auto &[channels, valid] : channelSelections(d)) {
            for (const auto &[value, validValue] : std::vector <std::pair <double, bool> > {
                     {range.min, true}, {range.max, true}, {defaultValue, true}, {range.max * 2.0 + 1.0, false}}) {
                attempt(r, valid && validValue, "setCompValues(" + str(channels) + ", " + std::to_string(param) + ", " + str(value) + ")",
                        [&] { return d.setCompValues(channels, p, repeat(value, channels.size()), true); });
            }
        }
    }
    for (const auto &[channels, valid] : channelSelections(d)) {
        attempt(r, valid, "digitalOffsetCompensation(" + str(channels) + ", true)",
                [&] { return d.digitalOffsetCompensation(channels, repeat(true, channels.size()), true); });
    }
}

void switchesAndChannels(Recorder &r) {
    auto &d = r.device;
    using Switch = ErrorCodes_t (MessageDispatcher::*)(std::vector <uint16_t>, std::vector <bool>, bool);
    const std::vector <std::pair <std::string, Switch> > switches {
        {"turnChannelsOn", &MessageDispatcher::turnChannelsOn}, {"enableStimulus", &MessageDispatcher::enableStimulus},
        {"turnCalSwOn", &MessageDispatcher::turnCalSwOn}, {"turnVcSwOn", &MessageDispatcher::turnVcSwOn},
        {"turnCcSwOn", &MessageDispatcher::turnCcSwOn}, {"enableCcStimulus", &MessageDispatcher::enableCcStimulus}};
    for (const auto &[name, method] : switches) {
        for (const auto &[channels, valid] : channelSelections(d)) {
            for (const bool on : {true, false}) {
                attempt(r, valid, name + "(" + str(channels) + ", " + str(on) + ")",
                        [&] { return (d.*method)(channels, repeat(on, channels.size()), true); });
            }
        }
    }
    for (const bool on : {true, false}) {
        r.call("turnVoltageStimulusOn(" + str(on) + ")", d.turnVoltageStimulusOn(on, true));
        r.call("turnCurrentStimulusOn(" + str(on) + ")", d.turnCurrentStimulusOn(on, true));
        r.call("turnVoltageReaderOn(" + str(on) + ")", d.turnVoltageReaderOn(on, true));
        r.call("turnCurrentReaderOn(" + str(on) + ")", d.turnCurrentReaderOn(on, true));
    }
    for (uint16_t source = 0; source < 10; source++) {
        attempt(r, false, "setSourceForVoltageChannel(" + std::to_string(source) + ")", [&] { return d.setSourceForVoltageChannel(source, true); });
        attempt(r, false, "setSourceForCurrentChannel(" + std::to_string(source) + ")", [&] { return d.setSourceForCurrentChannel(source, true); });
    }
    RangedMeasurement_t zapRange;
    d.getZapFeatures(zapRange);
    for (const auto &[channels, valid] : channelSelections(d)) {
        attempt(r, valid, "zap(" + str(channels) + ", max)", [&] { return d.zap(channels, measurement(zapRange.max, zapRange)); });
    }
}

void boardVoltages(Recorder &r) {
    auto &d = r.device;
    const auto boards = boardCount(d);
    RangedMeasurement_t gate, source;
    d.getGateVoltagesFeatures(gate);
    d.getSourceVoltagesFeatures(source);
    for (const auto &[selection, validBoards] : std::vector <Selection> {{{0}, boards > 0}, {allOf(boards), true}, {{boards}, false}}) {
        for (const auto &[value, valid] : probes(gate)) {
            attempt(r, validBoards && valid, "setGateVoltages(" + str(selection) + ", " + str(value) + ")",
                    [&] { return d.setGateVoltages(selection, repeat(value, selection.size()), true); });
        }
        for (const auto &[value, valid] : probes(source)) {
            attempt(r, validBoards && valid, "setSourceVoltages(" + str(selection) + ", " + str(value) + ")",
                    [&] { return d.setSourceVoltages(selection, repeat(value, selection.size()), true); });
        }
    }
}

void calibration(Recorder &r) {
    auto &d = r.device;
    using Setter = ErrorCodes_t (MessageDispatcher::*)(std::vector <uint16_t>, std::vector <Measurement_t>, bool);
    const std::vector <std::pair <std::string, Setter> > setters {
        {"setCalibVcCurrentGain", &MessageDispatcher::setCalibVcCurrentGain},
        {"setCalibVcCurrentOffset", &MessageDispatcher::setCalibVcCurrentOffset},
        {"setCalibCcVoltageGain", &MessageDispatcher::setCalibCcVoltageGain},
        {"setCalibCcVoltageOffset", &MessageDispatcher::setCalibCcVoltageOffset},
        {"setCalibVcVoltageGain", &MessageDispatcher::setCalibVcVoltageGain},
        {"setCalibVcVoltageOffset", &MessageDispatcher::setCalibVcVoltageOffset},
        {"setCalibCcCurrentGain", &MessageDispatcher::setCalibCcCurrentGain},
        {"setCalibCcCurrentOffset", &MessageDispatcher::setCalibCcCurrentOffset},
        {"setCalibRShuntConductance", &MessageDispatcher::setCalibRShuntConductance},
        {"setCalibRsCorrOffsetDac", &MessageDispatcher::setCalibRsCorrOffsetDac}};
    const std::vector <Measurement_t> values {{1.0, UnitPfxNone, ""}, {1.25, UnitPfxNone, ""}, {-3.0, UnitPfxMilli, "V"},
                                              {2.0, UnitPfxPico, "A"}, {1.0, UnitPfxNano, "S"}};
    for (const auto &[name, method] : setters) {
        for (const auto &[channels, valid] : channelSelections(d)) {
            for (const auto &value : values) {
                attempt(r, valid, name + "(" + str(channels) + ", " + str(value) + ")",
                        [&] { return (d.*method)(channels, repeat(value, channels.size()), true); });
            }
        }
    }
}

void miscellaneous(Recorder &r) {
    auto &d = r.device;
    for (const bool flag : {true, false}) {
        r.call("resetAsic(" + str(flag) + ")", d.resetAsic(flag, true));
        r.call("resetFpga(" + str(flag) + ")", d.resetFpga(flag, true));
    }
    attempt(r, false, "setDebugBit(0, 3, true)", [&] { return d.setDebugBit(0, 3, true); });
    attempt(r, false, "setDebugBit(1, 15, false)", [&] { return d.setDebugBit(1, 15, false); });
    attempt(r, false, "setDebugWord(2, 0xA5A5)", [&] { return d.setDebugWord(2, 0xA5A5); });
    std::vector <std::string> names;
    std::vector <bool> flagDefaults;
    d.getCustomFlags(names, flagDefaults);
    for (uint16_t i = 0; i <= names.size(); i++) {
        attempt(r, i < names.size(), "setCustomFlag(" + std::to_string(i) + ", true)", [&] { return d.setCustomFlag(i, true, true); });
    }
    std::vector <std::vector <std::string> > optionNames;
    std::vector <uint16_t> optionDefaults;
    d.getCustomOptions(names, optionNames, optionDefaults);
    for (uint16_t i = 0; i <= names.size(); i++) {
        const auto count = i < optionNames.size() ? optionNames[i].size() : 1;
        for (uint16_t value = 0; value <= count; value++) {
            attempt(r, i < names.size() && value < count, "setCustomOption(" + std::to_string(i) + ", " + std::to_string(value) + ")",
                    [&] { return d.setCustomOption(i, value, true); });
        }
    }
    std::vector <RangedMeasurement_t> doubleRanges;
    std::vector <double> doubleDefaults;
    d.getCustomDoubles(names, doubleRanges, doubleDefaults);
    for (uint16_t i = 0; i <= names.size(); i++) {
        const auto range = i < doubleRanges.size() ? doubleRanges[i] : RangedMeasurement_t();
        for (const double value : {range.min, range.max, 0.0}) {
            attempt(r, i < names.size(), "setCustomDouble(" + std::to_string(i) + ", " + str(value) + ")",
                    [&] { return d.setCustomDouble(i, value, true); });
        }
    }
    r.call("setVoltageReference(10 mV)", d.setVoltageReference({10.0, UnitPfxMilli, "V"}, true));
    r.call("setCoolingFansSpeed(1000 rpm)", d.setCoolingFansSpeed({1000.0, UnitPfxNone, "rpm"}, true));
    r.call("sendCommands()", d.sendCommands());
}


/* ---------------------------------------------------------------------------------------------------------------- */
/*  Scenarios added after the Phase 0 review (docs/research/phase0-oracle-review.md)                              */
/* ---------------------------------------------------------------------------------------------------------------- */

template <typename T>
std::string strNested(const std::vector <std::vector <T> > &values) {
    std::string text;
    for (const auto &v : values) {
        text += str(v);
    }
    return "{" + text + "}";
}

/*! Every feature getter: what a GUI reads to build itself */
void recordFeatures(Recorder &r) {
    auto &d = r.device;
    { std::vector <RangedMeasurement_t> v; uint16_t def = 0; const auto e = d.getVCCurrentRanges(v, def); r.get("getVCCurrentRanges", e, str(v) + " default " + std::to_string(def)); }
    { std::vector <RangedMeasurement_t> v; std::vector <uint16_t> defs; const auto e = d.getVCCurrentRanges(v, defs); r.get("getVCCurrentRanges(per channel defaults)", e, str(defs)); }
    { std::vector <RangedMeasurement_t> v; uint16_t def = 0; const auto e = d.getVCVoltageRanges(v, def); r.get("getVCVoltageRanges", e, str(v) + " default " + std::to_string(def)); }
    { std::vector <RangedMeasurement_t> v; uint16_t def = 0; const auto e = d.getCCCurrentRanges(v, def); r.get("getCCCurrentRanges", e, str(v) + " default " + std::to_string(def)); }
    { std::vector <RangedMeasurement_t> v; uint16_t def = 0; const auto e = d.getCCVoltageRanges(v, def); r.get("getCCVoltageRanges", e, str(v) + " default " + std::to_string(def)); }
    { std::vector <Measurement_t> v; const auto e = d.getVCCurrentFilters(v); r.get("getVCCurrentFilters", e, str(v)); }
    { std::vector <Measurement_t> v; const auto e = d.getVCVoltageFilters(v); r.get("getVCVoltageFilters", e, str(v)); }
    { std::vector <Measurement_t> v; const auto e = d.getCCCurrentFilters(v); r.get("getCCCurrentFilters", e, str(v)); }
    { std::vector <Measurement_t> v; const auto e = d.getCCVoltageFilters(v); r.get("getCCVoltageFilters", e, str(v)); }
    { std::vector <Measurement_t> v; const auto e = d.getSamplingRatesFeatures(v); r.get("getSamplingRatesFeatures", e, str(v)); }
    { std::vector <Measurement_t> v; const auto e = d.getRealSamplingRatesFeatures(v); r.get("getRealSamplingRatesFeatures", e, str(v)); }
    { std::vector <uint32_t> v; const auto e = d.getClockDividers(v); r.get("getClockDividers", e, str(v)); }
    { std::vector <ClampingModality_t> v; const auto e = d.getClampingModalitiesFeatures(v); std::vector <int> n(v.begin(), v.end()); r.get("getClampingModalitiesFeatures", e, str(n)); }
    { uint16_t v = 0, c = 0; const auto e = d.getChannelNumberFeatures(v, c); r.get("getChannelNumberFeatures", e, std::to_string(v) + " " + std::to_string(c)); }
    { int v = 0, c = 0, g = 0; const auto e = d.getChannelNumberFeatures(v, c, g); r.get("getChannelNumberFeatures(gp)", e, std::to_string(g)); }
    { uint16_t b = 0; const auto e = d.getBoardsNumberFeatures(b); r.get("getBoardsNumberFeatures", e, std::to_string(b)); }
    { uint32_t b = 0; const auto e = d.getStimulusBlockSize(b); r.get("getStimulusBlockSize", e, std::to_string(b)); }
    { uint32_t v = 0; const auto e = d.getMaxProtocolItemsFeature(v); r.get("getMaxProtocolItemsFeature", e, std::to_string(v)); }
    { RangedMeasurement_t v; const auto e = d.getTimeProtocolRangeFeature(v); r.get("getTimeProtocolRangeFeature", e, str(v)); }
    { RangedMeasurement_t v; const auto e = d.getFrequencyProtocolRangeFeature(v); r.get("getFrequencyProtocolRangeFeature", e, str(v)); }
    /*! These two do not check the range index: only valid indexes are asked */
    for (uint16_t i = 0; i < vcVoltageRanges(d).size(); i++) {
        RangedMeasurement_t v;
        const auto e = d.getVoltageProtocolRangeFeature(i, v);
        r.get("getVoltageProtocolRangeFeature(" + std::to_string(i) + ")", e, str(v));
    }
    for (uint16_t i = 0; i < ccCurrentRanges(d).size(); i++) {
        RangedMeasurement_t v;
        const auto e = d.getCurrentProtocolRangeFeature(i, v);
        r.get("getCurrentProtocolRangeFeature(" + std::to_string(i) + ")", e, str(v));
    }
    r.get("hasProtocols", d.hasProtocols(), "");
    r.get("hasProtocolStepFeature", d.hasProtocolStepFeature(), "");
    r.get("hasProtocolRampFeature", d.hasProtocolRampFeature(), "");
    r.get("hasProtocolSinFeature", d.hasProtocolSinFeature(), "");
    r.get("isEpisodic", d.isEpisodic(), "");
    r.get("hasProperHeaderPackets", d.hasProperHeaderPackets(), "");
    { std::vector <RangedMeasurement_t> v; const auto e = d.getVoltageHoldTunerFeatures(v); r.get("getVoltageHoldTunerFeatures", e, str(v)); }
    { std::vector <RangedMeasurement_t> v; const auto e = d.getVoltageHalfFeatures(v); r.get("getVoltageHalfFeatures", e, str(v)); }
    { std::vector <RangedMeasurement_t> v; const auto e = d.getCurrentHoldTunerFeatures(v); r.get("getCurrentHoldTunerFeatures", e, str(v)); }
    { std::vector <RangedMeasurement_t> v; const auto e = d.getCurrentHalfFeatures(v); r.get("getCurrentHalfFeatures", e, str(v)); }
    { std::vector <RangedMeasurement_t> v; RangedMeasurement_t t; const auto e = d.getVoltageRampTunerFeatures(v, t); r.get("getVoltageRampTunerFeatures", e, str(v) + " duration " + str(t)); }
    { std::vector <RangedMeasurement_t> v; const auto e = d.getLiquidJunctionRangesFeatures(v); r.get("getLiquidJunctionRangesFeatures", e, str(v)); }
    { RangedMeasurement_t v; const auto e = d.getGateVoltagesFeatures(v); r.get("getGateVoltagesFeatures", e, str(v)); }
    { RangedMeasurement_t v; const auto e = d.getSourceVoltagesFeatures(v); r.get("getSourceVoltagesFeatures", e, str(v)); }
    { RangedMeasurement_t v; const auto e = d.getZapFeatures(v); r.get("getZapFeatures", e, str(v)); }
    { RangedMeasurement_t v; const auto e = d.getOnTimeFeatures(v); r.get("getOnTimeFeatures", e, str(v)); }
    { RangedMeasurement_t v; const auto e = d.getCoolingFansSpeedRange(v); r.get("getCoolingFansSpeedRange", e, str(v)); }
    { std::vector <std::string> n; std::vector <RangedMeasurement_t> v; const auto e = d.getTemperatureChannelsFeatures(n, v); r.get("getTemperatureChannelsFeatures", e, str(v)); }
    { uint32_t v = 0; const auto e = d.getMaxDownsamplingRatioFeature(v); r.get("getMaxDownsamplingRatioFeature", e, std::to_string(v)); }
    { uint32_t v = 0; const auto e = d.getRxDataBufferSize(v); r.get("getRxDataBufferSize", e, std::to_string(v)); }
    { uint32_t v = 0; const auto e = d.getCalibrationEepromSize(v); r.get("getCalibrationEepromSize", e, std::to_string(v)); }
    { ChannelSources_t v, c; const auto e = d.getAvailableChannelsSourcesFeatures(v, c);
      r.get("getAvailableChannelsSourcesFeatures", e, str(std::vector <int> {v.VoltageFromVoltageClamp, v.CurrentFromVoltageClamp, v.VoltageFromCurrentClamp, v.CurrentFromCurrentClamp, v.VoltageFromDynamicClamp, v.CurrentFromDynamicClamp, v.VoltageFromVoltagePlusDynamicClamp, v.CurrentFromCurrentPlusDynamicClamp})
             + str(std::vector <int> {c.VoltageFromVoltageClamp, c.CurrentFromVoltageClamp, c.VoltageFromCurrentClamp, c.CurrentFromCurrentClamp, c.VoltageFromDynamicClamp, c.CurrentFromDynamicClamp, c.VoltageFromVoltagePlusDynamicClamp, c.CurrentFromCurrentPlusDynamicClamp})); }
    { std::vector <std::string> n; std::vector <bool> v; const auto e = d.getCustomFlags(n, v); r.get("getCustomFlags", e, std::to_string(n.size()) + " " + str(v)); for (const auto &x : n) { r.note("flag " + str(x)); } }
    { std::vector <std::string> n; std::vector <std::vector <std::string> > o; std::vector <uint16_t> v; const auto e = d.getCustomOptions(n, o, v);
      r.get("getCustomOptions", e, std::to_string(n.size()) + " " + str(v));
      for (size_t i = 0; i < n.size(); i++) { std::string all; for (const auto &x : (i < o.size() ? o[i] : std::vector <std::string> {})) { all += str(x) + " "; } r.note("option " + str(n[i]) + ": " + all); } }
    { std::vector <std::string> n; std::vector <RangedMeasurement_t> rg; std::vector <double> v; const auto e = d.getCustomDoubles(n, rg, v);
      r.get("getCustomDoubles", e, str(rg) + " " + str(v)); for (const auto &x : n) { r.note("double " + str(x)); } }
    for (int type = 0; type < MessageDispatcher::CompensationTypesNum; type++) {
        std::vector <std::string> o;
        const auto e = d.getCompOptionsFeatures(static_cast <MessageDispatcher::CompensationTypes_t> (type), o);
        std::string all;
        for (const auto &x : o) { all += str(x) + " "; }
        r.get("getCompOptionsFeatures(" + std::to_string(type) + ")", e, all);
    }
    for (int param = 0; param < MessageDispatcher::CompensationUserParamsNum; param++) {
        const auto p = static_cast <MessageDispatcher::CompensationUserParams_t> (param);
        std::vector <RangedMeasurement_t> ranges(channelCount(d));
        double def = 0.0;
        const auto e = d.getCompFeatures(p, ranges, def);
        r.get("getCompFeatures(" + std::to_string(param) + ")", e, (ranges.empty() ? std::string("{}") : str(ranges[0])) + " default " + str(def));
        r.get("hasCompFeature(" + std::to_string(param) + ")", d.hasCompFeature(p), "");
        CompensationControl_t c;
        const auto ec = d.getCompensationControl(p, c);
        r.get("getCompensationControl(" + std::to_string(param) + ")", ec, str(c.implemented) + " " + str(c.min) + " " + str(c.max) + " " + str(c.minCompensable)
              + " " + str(c.maxCompensable) + " " + str(c.steps) + " " + str(c.step) + " " + std::to_string(c.decimals) + " " + str(c.value)
              + " [" + std::to_string(c.prefix) + "]" + c.unit + " " + str(c.name));
    }
}

/*! The selection state: what the device reports as currently selected */
void recordState(Recorder &r) {
    auto &d = r.device;
    { ClampingModality_t m; const auto e = d.getClampingModality(m); r.get("getClampingModality", e, std::to_string(m)); }
    { uint32_t i = 0; const auto e = d.getVCCurrentRangeIdx(i); r.get("getVCCurrentRangeIdx", e, std::to_string(i)); }
    { uint32_t i = 0; const auto e = d.getVCVoltageRangeIdx(i); r.get("getVCVoltageRangeIdx", e, std::to_string(i)); }
    { uint32_t i = 0; const auto e = d.getCCCurrentRangeIdx(i); r.get("getCCCurrentRangeIdx", e, std::to_string(i)); }
    { uint32_t i = 0; const auto e = d.getCCVoltageRangeIdx(i); r.get("getCCVoltageRangeIdx", e, std::to_string(i)); }
    { RangedMeasurement_t v; const auto e = d.getVoltageRange(v); r.get("getVoltageRange", e, str(v)); }
    { RangedMeasurement_t v; const auto e = d.getCurrentRange(v); r.get("getCurrentRange", e, str(v)); }
    { uint32_t i = 0; const auto e = d.getSamplingRateIdx(i); r.get("getSamplingRateIdx", e, std::to_string(i)); }
    { Measurement_t v; const auto e = d.getSamplingRate(v); r.get("getSamplingRate", e, str(v)); }
    { uint32_t i = 0; const auto e = d.getVCCurrentFilterIdx(i); r.get("getVCCurrentFilterIdx", e, std::to_string(i)); }
    { uint32_t i = 0; const auto e = d.getCCVoltageFilterIdx(i); r.get("getCCVoltageFilterIdx", e, std::to_string(i)); }
    { uint32_t i = 0; const auto e = d.getClockDividerIdx(i); r.get("getClockDividerIdx", e, std::to_string(i)); }
    { RangedMeasurement_t v; const auto e = d.getLiquidJunctionRange(v); r.get("getLiquidJunctionRange", e, str(v)); }
    { std::vector <Measurement_t> v; const auto e = d.getVoltageHoldTuner(v); r.get("getVoltageHoldTuner", e, str(v)); }
    { std::vector <std::vector <double> > m; const auto e = d.getCompValueMatrix(m); r.get("getCompValueMatrix", e, strNested(m)); }
}

void features(Recorder &r) {
    auto &d = r.device;
    r.note("after connect");
    recordFeatures(r);
    recordState(r);
    const auto n = static_cast <uint32_t> (modalities(d).size());
    for (uint32_t m = 0; m < n; m++) {
        r.call("setClampingModality(" + std::to_string(m) + ", true, true)", d.setClampingModality(m, true, true));
        recordState(r);
        { std::vector <RangedMeasurement_t> v; const auto e = d.getVoltageHoldTunerFeatures(v); r.get("getVoltageHoldTunerFeatures", e, str(v)); }
        { std::vector <RangedMeasurement_t> v; const auto e = d.getCurrentHoldTunerFeatures(v); r.get("getCurrentHoldTunerFeatures", e, str(v)); }
    }
    const auto vcCurrent = vcCurrentRanges(d);
    for (uint16_t i = 0; i < vcCurrent.size(); i++) {
        r.call("setVCCurrentRange(" + std::to_string(i) + ", true)", d.setVCCurrentRange(i, true));
        recordState(r);
    }
}

/*! Devices whose stimulus DACs drive blocks of channels (24x: blocks of 8, 32x: blocks of 4) */
void channelGroups(Recorder &r) {
    auto &d = r.device;
    uint32_t block = 1;
    d.getStimulusBlockSize(block);
    r.note("stimulus block size " + std::to_string(block));
    const uint16_t n = channelCount(d);
    if (block <= 1 || n <= block) {
        return;
    }
    if (const auto vc = modalityIndex(d, VOLTAGE_CLAMP)) {
        r.call("setClampingModality(VOLTAGE_CLAMP)", d.setClampingModality(*vc, true, true));
    }
    const auto ranges = vcVoltageRanges(d);
    if (ranges.empty()) {
        return;
    }
    const auto range = ranges[0];
    const auto B = static_cast <uint16_t> (block);
    /*! A different value on every channel of the first block: which one does the block take? */
    std::vector <uint16_t> firstBlock = allOf(B);
    std::vector <Measurement_t> distinct;
    for (uint16_t i = 0; i < B; i++) {
        const double fraction = B > 1 ? static_cast <double> (i) / (B - 1) : 0.0;
        const double steps = std::floor((range.max - range.min) * fraction / range.step);
        distinct.push_back(measurement(range.min + steps * range.step, range));
    }
    r.call("setVoltageHoldTuner(first block, distinct)", d.setVoltageHoldTuner(firstBlock, distinct, true));
    r.call("setVoltageHoldTuner({last of block}, step)", d.setVoltageHoldTuner({static_cast <uint16_t> (B - 1)}, {measurement(range.step, range)}, true));
    r.call("setVoltageHoldTuner({last of block, first of next}, min max)",
           d.setVoltageHoldTuner({static_cast <uint16_t> (B - 1), B}, {measurement(range.min, range), measurement(range.max, range)}, true));
    for (uint16_t i = 1; i < ranges.size(); i++) {
        r.call("setVCVoltageRange(" + std::to_string(i) + ", true) re-encodes the stored values", d.setVCVoltageRange(i, true));
    }
    r.call("setVCVoltageRange(0, true)", d.setVCVoltageRange(0, true));
    r.call("setVoltageHalf(first block, distinct)", d.setVoltageHalf(firstBlock, distinct, true));
    const std::vector <Measurement_t> gains {{1.0, UnitPfxNone, ""}, {1.1, UnitPfxNone, ""}, {0.9, UnitPfxNone, ""}, {1.2, UnitPfxNone, ""}};
    const std::vector <Measurement_t> offsets {{0.0, UnitPfxMilli, "V"}, {1.0, UnitPfxMilli, "V"}, {-1.0, UnitPfxMilli, "V"}, {2.0, UnitPfxMilli, "V"}};
    std::vector <Measurement_t> g, o;
    for (uint16_t i = 0; i < B; i++) {
        g.push_back(gains[i % gains.size()]);
        o.push_back(offsets[i % offsets.size()]);
    }
    r.call("setCalibVcVoltageGain(first block, distinct)", d.setCalibVcVoltageGain(firstBlock, g, true));
    r.call("setCalibVcVoltageOffset(first block, distinct)", d.setCalibVcVoltageOffset(firstBlock, o, true));
    r.call("setCalibVcVoltageGain({last of block, first of next})", d.setCalibVcVoltageGain({static_cast <uint16_t> (B - 1), B}, {gains[1], gains[2]}, true));
    recordState(r);
}

/*! Values out of range are clipped and stored: later range switches re-encode the stored value */
void clipping(Recorder &r) {
    auto &d = r.device;
    if (const auto vc = modalityIndex(d, VOLTAGE_CLAMP)) {
        r.call("setClampingModality(VOLTAGE_CLAMP)", d.setClampingModality(*vc, true, true));
    }
    const auto vRanges = vcVoltageRanges(d);
    for (uint16_t i = 0; i < vRanges.size(); i++) {
        r.call("setVCVoltageRange(" + std::to_string(i) + ", true)", d.setVCVoltageRange(i, true));
        const auto above = measurement(vRanges[i].max + 10.0 * vRanges[i].step, vRanges[i]);
        const auto below = measurement(vRanges[i].min - 10.0 * vRanges[i].step, vRanges[i]);
        r.call("setVoltageHoldTuner({0}, above max)", d.setVoltageHoldTuner({0}, {above}, true));
        r.call("setVoltageHalf({0}, below min)", d.setVoltageHalf({0}, {below}, true));
        r.call("setVCVoltageRange(" + std::to_string((i + 1) % vRanges.size()) + ", true)", d.setVCVoltageRange((i + 1) % vRanges.size(), true));
        recordState(r);
    }
    const auto cc = modalityIndex(d, CURRENT_CLAMP);
    if (!cc) {
        return;
    }
    r.call("setClampingModality(CURRENT_CLAMP)", d.setClampingModality(*cc, true, true));
    const auto cRanges = ccCurrentRanges(d);
    for (uint16_t i = 0; i < cRanges.size(); i++) {
        r.call("setCCCurrentRange(" + std::to_string(i) + ", true)", d.setCCCurrentRange(i, true));
        const auto above = measurement(cRanges[i].max + 10.0 * cRanges[i].step, cRanges[i]);
        r.call("setCurrentHoldTuner({0}, above max)", d.setCurrentHoldTuner({0}, {above}, true));
        r.call("setCCCurrentRange(" + std::to_string((i + 1) % cRanges.size()) + ", true)", d.setCCCurrentRange((i + 1) % cRanges.size(), true));
    }
}

/*! Digital outputs per item and the limits of the sine frequency */
void protocolDetails(Recorder &r) {
    auto &d = r.device;
    if (const auto vc = modalityIndex(d, VOLTAGE_CLAMP)) {
        r.call("setClampingModality(VOLTAGE_CLAMP)", d.setClampingModality(*vc, true, true));
    }
    const auto ranges = vcVoltageRanges(d);
    if (ranges.empty()) {
        return;
    }
    const auto v = [&](double x) { return measurement(x, ranges[0]); };
    RangedMeasurement_t time, frequency;
    d.getTimeProtocolRangeFeature(time);
    d.getFrequencyProtocolRangeFeature(frequency);
    const auto t = measurement(std::max(time.step * 1000.0, time.step), time);
    const auto t0 = measurement(0.0, time);
    const auto f = [&](double x) { return measurement(x, frequency); };
    r.call("setVoltageProtocolStructure(3, 2, 1, 0)", d.setVoltageProtocolStructure(3, 2, 1, v(0.0), true));
    for (const auto &outputs : std::vector <std::vector <uint16_t> > {{0, 1, 2, 3, 4, 15}, {3}, {}}) {
        r.call("setVoltageProtocolStep(0, digital " + str(outputs) + ")",
               d.setVoltageProtocolStep(0, 1, 1, false, v(0.0), v(0.0), t, t0, false, outputs));
    }
    for (const auto &[f0, f0Step, label] : std::vector <std::tuple <double, double, std::string> > {
             {frequency.step, 0.0, "f0 smallest"}, {frequency.max + frequency.step, 0.0, "f0 above max"},
             {frequency.max, frequency.min, "step at min"}, {frequency.max, frequency.min - frequency.step, "step below min"},
             {frequency.max, -frequency.step, "negative step"}, {0.0, 0.0, "f0 zero"}}) {
        attempt(r, label.find("above") == std::string::npos && label.find("below") == std::string::npos,
                "setVoltageProtocolSin(1, " + label + ")",
                [&] { return d.setVoltageProtocolSin(1, 2, 1, true, v(0.0), v(0.0), v(ranges[0].step), v(0.0), f(f0), f(f0Step), false, {}); });
    }
    r.call("startProtocol()", d.startProtocol());
}

/*! The largest state array a device accepts, and the first one it refuses */
void stateArrayLimits(Recorder &r) {
    auto &d = r.device;
    const Measurement_t ms = {1.0, UnitPfxMilli, "s"};
    const Measurement_t nA = {1.0, UnitPfxNano, "A"};
    const auto ranges = vcVoltageRanges(d);
    const auto volts = ranges.empty() ? RangedMeasurement_t() : ranges[0];
    for (const int count : {1, 2, 8, 16, 20, 32}) {
        attempt(r, false, "setStateArrayStructure(" + std::to_string(count) + ", 0, 1 ms)", [&] { return d.setStateArrayStructure(count, 0, ms); });
        attempt(r, false, "setStateArrayState(" + std::to_string(count - 1) + ")", [&] {
            return d.setStateArrayState(count - 1, measurement(volts.min, volts), true, ms, 0, nA * -1.0, nA, 0, true, false);
        });
        attempt(r, false, "setStateArrayStructure(" + std::to_string(count) + ", initial = count)", [&] { return d.setStateArrayStructure(count, count, ms); });
    }
}

/*! Fan speeds across the range (the fan coder switches between a fast and a slow trimmer) and the temperature PID */
void fansAndTemperature(Recorder &r) {
    auto &d = r.device;
    RangedMeasurement_t fans;
    const auto e = d.getCoolingFansSpeedRange(fans);
    r.get("getCoolingFansSpeedRange", e, str(fans));
    const int points = 16;
    for (int i = 0; i <= points; i++) {
        const double speed = fans.min + (fans.max - fans.min) * i / points;
        r.call("setCoolingFansSpeed(" + str(speed) + ")", d.setCoolingFansSpeed(measurement(speed, fans), true));
    }
    r.call("setCoolingFansSpeed(0)", d.setCoolingFansSpeed(measurement(0.0, fans), true));
    r.call("setCoolingFansSpeed(above max)", d.setCoolingFansSpeed(measurement(fans.max + 1000.0, fans), true));
    PidParams_t pid;
    pid.proportionalGain = 2.0;
    pid.integralGain = 0.5;
    pid.derivativeGain = 0.25;
    pid.integralAntiWindUp = 10.0;
    r.call("setTemperatureControlPid(2, 0.5, 0.25, 10)", d.setTemperatureControlPid(pid));
    r.call("setTemperatureControl(42 C, true)", d.setTemperatureControl({42.0, UnitPfxNone, "C"}, true));
    std::vector <std::string> names;
    std::vector <RangedMeasurement_t> channels;
    d.getTemperatureChannelsFeatures(names, channels);
    for (const double reading : {30.0, 45.0, 42.0}) {
        std::vector <Measurement_t> temperatures;
        for (const auto &c : channels) {
            temperatures.push_back({reading, c.prefix, c.unit});
        }
        attempt(r, !temperatures.empty(), "temperatures read " + str(reading), [&] {
            DeviceInspector::feedTemperatures(d, temperatures);
            return Success;
        });
    }
    r.call("setTemperatureControl(42 C, false)", d.setTemperatureControl({42.0, UnitPfxNone, "C"}, false));
}

/*! Compensations as a user applies them: global enable, per type, values while enabled, in every VC range pair, and CC */
void compensationsEnabled(Recorder &r) {
    auto &d = r.device;
    if (const auto vc = modalityIndex(d, VOLTAGE_CLAMP)) {
        r.call("setClampingModality(VOLTAGE_CLAMP)", d.setClampingModality(*vc, true, true));
    }
    r.call("enableVcCompensations(true)", d.enableVcCompensations(true, true));
    const auto iRanges = vcCurrentRanges(d);
    const auto vRanges = vcVoltageRanges(d);
    for (uint16_t i = 0; i < iRanges.size(); i++) {
        for (uint16_t v = 0; v < vRanges.size(); v++) {
            r.call("setVCCurrentRange(" + std::to_string(i) + ")", d.setVCCurrentRange(i, true));
            r.call("setVCVoltageRange(" + std::to_string(v) + ")", d.setVCVoltageRange(v, true));
            for (int type = 0; type < MessageDispatcher::VCCompensationsNum; type++) {
                r.call("enableCompensation({0}, " + std::to_string(type) + ", true)",
                       d.enableCompensation({0}, static_cast <MessageDispatcher::CompensationTypes_t> (type), {true}, true));
            }
            for (int param = 0; param < MessageDispatcher::CompensationUserParamsNum; param++) {
                const auto p = static_cast <MessageDispatcher::CompensationUserParams_t> (param);
                CompensationControl_t c;
                if (d.getCompensationControl(p, c) != Success || !c.implemented) {
                    continue;
                }
                for (const double value : {c.minCompensable, c.maxCompensable}) {
                    r.call("setCompValues({0}, " + std::to_string(param) + ", " + str(value) + ")", d.setCompValues({0}, p, {value}, true));
                }
            }
            recordState(r);
        }
    }
    r.call("enableVcCompensations(false)", d.enableVcCompensations(false, true));
    r.call("enableVcCompensations(true)", d.enableVcCompensations(true, true));
    const auto cc = modalityIndex(d, CURRENT_CLAMP);
    if (!cc) {
        return;
    }
    r.call("setClampingModality(CURRENT_CLAMP)", d.setClampingModality(*cc, true, true));
    r.call("enableCcCompensations(true)", d.enableCcCompensations(true, true));
    for (const auto type : {MessageDispatcher::CompCcCfast, MessageDispatcher::CompBridgeRes}) {
        r.call("enableCompensation({0}, " + std::to_string(type) + ", true)", d.enableCompensation({0}, type, {true}, true));
    }
    for (const auto p : {MessageDispatcher::U_CpCc, MessageDispatcher::U_BrB}) {
        CompensationControl_t c;
        if (d.getCompensationControl(p, c) != Success || !c.implemented) {
            continue;
        }
        for (const double value : {c.minCompensable, c.maxCompensable}) {
            r.call("setCompValues({0}, " + std::to_string(p) + ", " + str(value) + ")", d.setCompValues({0}, p, {value}, true));
        }
    }
    r.call("enableCcCompensations(false)", d.enableCcCompensations(false, true));
}

/*! A second connection must send exactly what the first one sent */
void reconnect(Recorder &r) {
    auto &d = r.device;
    const auto before = DeviceInspector::coderCount(d);
    r.call("setVCVoltageRange(0, true)", d.setVCVoltageRange(0, true));
    for (const auto &line : DeviceInspector::reconnect(d)) {
        r.note(line);
    }
    for (const auto &message : DeviceInspector::drainMessages(d)) {
        r.note("  " + message);
    }
    r.note("coders before " + std::to_string(before) + ", after " + std::to_string(DeviceInspector::coderCount(d)));
    recordState(r);
}

/*! Changes queued with applyFlag = false go out together in one message */
void batching(Recorder &r) {
    auto &d = r.device;
    const auto ranges = vcVoltageRanges(d);
    const auto range = ranges.size() > 1 ? ranges[1] : (ranges.empty() ? RangedMeasurement_t() : ranges[0]);
    r.call("setVCVoltageRange(1, false)", d.setVCVoltageRange(1, false));
    r.call("setVoltageHoldTuner({0}, step, false)", d.setVoltageHoldTuner({0}, {measurement(range.step, range)}, false));
    r.call("setSamplingRate(1, false)", d.setSamplingRate(1, false));
    r.call("setVCCurrentRange(0, false)", d.setVCCurrentRange(0, false));
    r.call("turnChannelsOn({0}, true, false)", d.turnChannelsOn({0}, {true}, false));
    r.call("sendCommands()", d.sendCommands());
}

/*! The sampling sweep in current clamp (another filter map applies), and after each clock divider */
void samplingCurrentClampAndDividers(Recorder &r) {
    auto &d = r.device;
    std::vector <Measurement_t> rates;
    d.getSamplingRatesFeatures(rates);
    const auto sweep = [&] {
        for (uint16_t i = 0; i < rates.size(); i++) {
            r.call("setSamplingRate(" + std::to_string(i) + ", true)", d.setSamplingRate(i, true));
            recordState(r);
        }
    };
    for (const auto modality : {CURRENT_CLAMP, ZERO_CURRENT_CLAMP}) {
        if (const auto idx = modalityIndex(d, modality)) {
            r.call("setClampingModality(" + std::to_string(modality) + ")", d.setClampingModality(*idx, true, true));
            sweep();
        }
    }
    if (const auto vc = modalityIndex(d, VOLTAGE_CLAMP)) {
        r.call("setClampingModality(VOLTAGE_CLAMP)", d.setClampingModality(*vc, true, true));
    }
    std::vector <uint32_t> dividers;
    d.getClockDividers(dividers);
    for (uint16_t c = 0; c < dividers.size(); c++) {
        r.call("setClockDiv(" + std::to_string(c) + ", true)", d.setClockDiv(c, true));
        sweep();
    }
}

}

const std::vector <Scenario> &scenarios() {
    static const std::vector <Scenario> list {
        {"ranges", ranges},
        {"sampling", sampling},
        {"clamping_modalities", clampingModalities},
        {"voltage_tuners", voltageTuners},
        {"current_tuners", currentTuners},
        {"voltage_protocols", voltageProtocols},
        {"current_protocols", currentProtocols},
        {"state_arrays", stateArrays},
        {"compensations", compensations},
        {"switches_and_channels", switchesAndChannels},
        {"board_voltages", boardVoltages},
        {"calibration", calibration},
        {"miscellaneous", miscellaneous},
        {"features", features},
        {"channel_groups", channelGroups},
        {"clipping", clipping},
        {"protocol_details", protocolDetails},
        {"state_array_limits", stateArrayLimits},
        {"fans_and_temperature", fansAndTemperature},
        {"compensations_enabled", compensationsEnabled},
        {"reconnect", reconnect},
        {"batching", batching},
        {"sampling_current_clamp_and_dividers", samplingCurrentClampAndDividers},
    };
    return list;
}

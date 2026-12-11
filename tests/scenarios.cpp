/*! The scenario corpus (PLAN.md, Phase 0): every part of the public API that encodes device data,
 *  driven with values taken from the device's own features, including boundaries and invalid values. */
#include "scenarios.h"

#include <algorithm>
#include <cstdio>
#include <numeric>
#include <optional>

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

template <typename T>
std::string str(const std::vector <T> &values) {
    std::string text;
    for (const auto &v : values) {
        if constexpr (std::is_same_v <T, uint16_t>) {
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

/*! Channel selections: first, last, all, a pair across a group-of-4 boundary, and one past the end (invalid) */
std::vector <Selection> channelSelections(MessageDispatcher &d) {
    const uint16_t n = channelCount(d);
    if (n == 0) {
        return {{{0}, false}};
    }
    std::vector <Selection> selections {{{0}, true}, {{static_cast <uint16_t> (n - 1)}, true}, {allOf(n), true}};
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
    };
    return list;
}

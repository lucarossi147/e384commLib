#ifndef SCENARIOS_H
#define SCENARIOS_H

#include <functional>
#include <string>
#include <vector>

#include "messagedispatcher.h"

/*! Records what a device sends for each public API call of a scenario. */
class Recorder {
public:
    using Sink = std::function <void(const std::string &line)>;

    /*! Every recorded line is also passed to `sink` as soon as it is recorded (so a crash keeps what came before). */
    explicit Recorder(MessageDispatcher &device, Sink sink = [](const std::string &) {});

    MessageDispatcher &device;

    /*! Records the call, its return code and every message it queued for the device. */
    void call(const std::string &description, ErrorCodes_t result);

    /*! Like call(), but runs the call in a child process and does not keep its effects: for deliberately invalid
     *  input, which the original code may not survive (a crash is recorded as "<crashed: signal N>"). */
    void isolated(const std::string &description, const std::function <ErrorCodes_t()> &invoke);

    /*! Records a getter: its return code and the value it returned (as text). */
    void get(const std::string &description, ErrorCodes_t result, const std::string &value);

    /*! Records a line that is not an API call (e.g. a note about what the scenario is about to do). */
    void note(const std::string &text);

    std::string text() const;

private:
    void add(const std::string &line);

    Sink sink;
    std::vector <std::string> lines;
};

/*! A scenario drives one device through a part of the public API. Scenarios read the device's own features
 *  (ranges, channels, modalities) so the same scenario fits every device; calls a device does not support
 *  are recorded with their error code, which is part of the behaviour too. */
struct Scenario {
    std::string name;
    std::function <void(Recorder &)> run;
};

const std::vector <Scenario> &scenarios();

#endif // SCENARIOS_H

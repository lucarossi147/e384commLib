/*! Runs one (device, scenario) and writes its command trace to stdout.
 *
 *      e384commlib_trace_runner <DeviceClass> <scenario|connect>
 *
 *  Each case runs in a fresh process started by the tests (with address randomization off), so the original
 *  code's undefined behaviour, where there is some, plays out the same way on every run. */
#include <cstdio>
#include <cstring>
#include <new>
#include <string>

#include <unistd.h>

#include "devicecatalogue.h"
#include "deviceinspector.h"
#include "scenarios.h"

namespace {

void writeAll(const std::string &text) {
    for (size_t written = 0; written < text.size(); ) {
        const ssize_t n = write(STDOUT_FILENO, text.data() + written, text.size() - written);
        if (n <= 0) {
            return;
        }
        written += static_cast <size_t> (n);
    }
}

void writeLines(const std::vector <std::string> &lines) {
    for (const auto &line : lines) {
        writeAll(line + "\n");
    }
}

const DeviceKind *find(const std::string &name) {
    for (const auto &kind : deviceCatalogue()) {
        if (kind.name == name) {
            return &kind;
        }
    }
    return nullptr;
}

const Scenario *findScenario(const std::string &name) {
    for (const auto &s : scenarios()) {
        if (s.name == name) {
            return &s;
        }
    }
    return nullptr;
}

}

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s <DeviceClass> <scenario|connect>\n", argv[0]);
        return 2;
    }
    const DeviceKind *kind = find(argv[1]);
    const Scenario *scenario = findScenario(argv[2]);
    if (kind == nullptr || (scenario == nullptr && std::string(argv[2]) != "connect")) {
        std::fprintf(stderr, "unknown device or scenario\n");
        return 2;
    }
    try {
        void *memory = ::operator new(kind->size, std::align_val_t(kind->align));
        std::memset(memory, 0, kind->size);
        MessageDispatcher *device = kind->construct(memory, "TRACE");
        const auto bringUp = DeviceInspector::bringUp(*device);
        const auto connectMessages = DeviceInspector::drainMessages(*device);
        if (scenario == nullptr) {
            writeLines(bringUp);
            writeLines(connectMessages);
            return 0;
        }
        Recorder recorder(*device, [](const std::string &line) { writeAll(line); });
        scenario->run(recorder);
        /*! The device is not destroyed: the process ends right after */
    } catch (...) {
        return 3;
    }
    return 0;
}

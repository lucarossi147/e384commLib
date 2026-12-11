/*! Command traces: for every device and every scenario, the exact messages the library queues for the device
 *  (word index = value, trigger, reset control) and every call's return code must stay the same.
 *  Goldens live in tests/golden/trace/<Class>/<scenario>.txt.
 *
 *  Each (device, scenario) runs in its own process (tests/tracerunner.cpp), so a crash or a hang in the original
 *  code is recorded as part of its behaviour instead of stopping the whole suite. */
#include <string>

#include <signal.h>
#include <sys/personality.h>
#include <sys/wait.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include "devicecatalogue.h"
#include "goldenfile.h"
#include "scenarios.h"

namespace {

constexpr unsigned kTimeoutSeconds = 120;

struct Case {
    DeviceKind device;
    std::string scenario; /*!< "connect" for the bring-up sequence itself */
};

std::string readAll(int fd) {
    std::string text;
    char buffer[65536];
    for (ssize_t n; (n = read(fd, buffer, sizeof(buffer))) > 0; ) {
        text.append(buffer, static_cast <size_t> (n));
    }
    return text;
}

/*! Trace of the case, produced by the trace runner. Abnormal ends are part of the text. */
std::string trace(const Case &c) {
    int fds[2];
    if (pipe(fds) != 0) {
        return "<pipe failed>";
    }
    std::fflush(nullptr);
    const pid_t pid = fork();
    if (pid == 0) {
        close(fds[0]);
        dup2(fds[1], STDOUT_FILENO);
        close(fds[1]);
        personality(ADDR_NO_RANDOMIZE); /*!< Same memory layout on every run */
        alarm(kTimeoutSeconds);
        execl(E384COMMLIB_TRACE_RUNNER, E384COMMLIB_TRACE_RUNNER, c.device.name.c_str(), c.scenario.c_str(), nullptr);
        _exit(127);
    }
    close(fds[1]);
    const std::string text = readAll(fds[0]);
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM) {
        return text + "<timeout>\n";
    }
    if (WIFSIGNALED(status) || (WIFEXITED(status) && WEXITSTATUS(status) != 0)) {
        /*! Which signal or exception depends on the memory layout when the failure is undefined behaviour,
         *  so only the fact that the scenario was aborted is recorded. */
        return text + "<aborted: the original code crashed or threw here, see docs/quirks.md>\n";
    }
    return text;
}

std::vector <Case> allCases() {
    std::vector <Case> cases;
    for (const auto &device : deviceCatalogue()) {
        cases.push_back({device, "connect"});
        for (const auto &s : scenarios()) {
            cases.push_back({device, s.name});
        }
    }
    return cases;
}

class CommandTrace : public ::testing::TestWithParam <Case> {};

TEST_P(CommandTrace, MatchesTheOriginalCode) {
    const auto &c = GetParam();
    golden::expectMatches("trace/" + c.device.name + "/" + c.scenario + ".txt", trace(c));
}

INSTANTIATE_TEST_SUITE_P(AllDevices, CommandTrace, ::testing::ValuesIn(allCases()),
                         [](const auto &info) { return info.param.device.name + "_" + info.param.scenario; });

void PrintTo(const Case &c, std::ostream *os) {
    *os << c.device.name << "/" << c.scenario;
}

}

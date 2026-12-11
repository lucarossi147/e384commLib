/*! Construction snapshots: every device must be built exactly as the original constructors built it.
 *
 *  The snapshot (tests/deviceinspector.h) lists every member a constructor sets and every coder's layout
 *  and scaling. Goldens live in tests/golden/snapshot/<Class>.txt. */
#include <cstring>
#include <new>
#include <optional>
#include <sstream>

#include <gtest/gtest.h>

#include "devicecatalogue.h"
#include "deviceinspector.h"
#include "goldenfile.h"
#include "messagedispatcher.h"

namespace {

/*! Builds the device on memory filled with `fill`, so a member the constructor forgets to set shows up
 *  as a difference between two fills. */
std::string snapshotOnMemoryFilledWith(const DeviceKind &kind, unsigned char fill) {
    void *memory = ::operator new(kind.size, std::align_val_t(kind.align));
    std::memset(memory, fill, kind.size);
    MessageDispatcher *device = kind.construct(memory, "SNAPSHOT");
    const std::string text = DeviceInspector::snapshot(*device);
    device->~MessageDispatcher();
    ::operator delete(memory, std::align_val_t(kind.align));
    return text;
}

/*! Lines that differ between the two fills are members the original constructor never sets: their value is
 *  whatever was in memory. They are recorded as "<uninitialized>" so the golden stays deterministic and the
 *  refactor has to preserve (or knowingly fix) the omission. Returns nothing if the two fills disagree on
 *  the shape of the snapshot (e.g. a container size read from uninitialized memory). */
std::optional <std::string> snapshotMarkingUninitialized(const DeviceKind &kind) {
    std::istringstream zeros(snapshotOnMemoryFilledWith(kind, 0x00));
    std::istringstream ones(snapshotOnMemoryFilledWith(kind, 0xFF));
    std::string text, z, o;
    while (true) {
        const bool hz = static_cast <bool> (std::getline(zeros, z));
        const bool ho = static_cast <bool> (std::getline(ones, o));
        if (hz != ho) {
            return std::nullopt;
        }
        if (!hz) {
            return text;
        }
        const auto name = z.substr(0, z.find(" = "));
        if (z != o && name != o.substr(0, o.find(" = "))) {
            return std::nullopt;
        }
        text += (z == o ? z : name + " = <uninitialized>") + "\n";
    }
}

class DeviceSnapshot : public ::testing::TestWithParam <DeviceKind> {};

TEST_P(DeviceSnapshot, MatchesTheOriginalConstructor) {
    const auto snapshot = snapshotMarkingUninitialized(GetParam());
    ASSERT_TRUE(snapshot.has_value()) << "the snapshot's shape depends on uninitialized memory";
    golden::expectMatches("snapshot/" + GetParam().name + ".txt", *snapshot);
}

INSTANTIATE_TEST_SUITE_P(AllDevices, DeviceSnapshot, ::testing::ValuesIn(deviceCatalogue()),
                         [](const auto &info) { return info.param.name; });

}

void PrintTo(const DeviceKind &kind, std::ostream *os) {
    *os << kind.name;
}

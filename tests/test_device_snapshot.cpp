/*! Golden snapshots: a device must look exactly the same after any refactor of how it is built.
 *
 *  The golden files in tests/golden were generated from the original, hand-written constructors.
 *  To regenerate them on purpose, run the tests with E384COMMLIB_UPDATE_GOLDEN=1 and review the diff.
 */
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <new>
#include <sstream>

#include <gtest/gtest.h>

#include "deviceinspector.h"
#include "emcr384patchclamp_prot_v04_fw_v03.h"
#include "emcr384patchclamp_prot_v04_fw_v04.h"
#include "emcr384patchclamp_prot_v04_fw_v05.h"
#include "emcr384patchclamp_prot_v05_fw_v06.h"

namespace {

std::string goldenPath(const std::string &device) {
    return std::string(E384COMMLIB_GOLDEN_DIR) + "/" + device + ".txt";
}

std::string readFile(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

/*! First line where the two texts differ, for a readable failure message */
std::string firstDifference(const std::string &expected, const std::string &actual) {
    std::istringstream e(expected), a(actual);
    std::string el, al;
    for (int line = 1; ; line++) {
        const bool he = static_cast <bool> (std::getline(e, el));
        const bool ha = static_cast <bool> (std::getline(a, al));
        if (!he && !ha) {
            return "no difference";
        }
        if (!he || !ha || el != al) {
            return "line " + std::to_string(line) + "\n  expected: " + (he ? el : "<end>")
                    + "\n  actual:   " + (ha ? al : "<end>");
        }
    }
}

/*! Builds the device on memory filled with a given byte, so a member the constructor forgets to set shows up
 *  as a difference between two fills. */
template <typename Device>
std::string snapshotOnMemoryFilledWith(unsigned char fill) {
    void *memory = ::operator new(sizeof(Device), std::align_val_t(alignof(Device)));
    std::memset(memory, fill, sizeof(Device));
    auto *device = new (memory) Device("SNAPSHOT");
    const std::string text = DeviceInspector::snapshot(*device);
    device->~Device();
    ::operator delete(memory, std::align_val_t(alignof(Device)));
    return text;
}

template <typename Device>
void expectMatchesGolden(const std::string &name) {
    const std::string actual = snapshotOnMemoryFilledWith <Device> (0x00);

    if (std::getenv("E384COMMLIB_UPDATE_GOLDEN") != nullptr) {
        std::ofstream(goldenPath(name), std::ios::binary) << actual;
        GTEST_SKIP() << "golden file written: " << goldenPath(name);
    }

    const std::string expected = readFile(goldenPath(name));
    ASSERT_FALSE(expected.empty()) << "missing golden file " << goldenPath(name);
    EXPECT_TRUE(expected == actual) << firstDifference(expected, actual);
}

}

/*! One golden test and one initialization test per device class */
#define DEVICE_SNAPSHOT_TESTS(Device) \
    TEST(DeviceSnapshot, Device##_MatchesGolden) { \
        expectMatchesGolden <Device> (#Device); \
    } \
    TEST(DeviceSnapshot, Device##_SnapshotOnlyReadsInitializedState) { \
        const auto zeros = snapshotOnMemoryFilledWith <Device> (0x00); \
        const auto ones = snapshotOnMemoryFilledWith <Device> (0xFF); \
        EXPECT_TRUE(zeros == ones) << firstDifference(zeros, ones); \
    }

/*! Emcr384PatchClamp_prot_v04_fw_v04 and the classes that inherit its constructor */
DEVICE_SNAPSHOT_TESTS(Emcr384PatchClamp_prot_v04_fw_v04)
DEVICE_SNAPSHOT_TESTS(Emcr384PatchClamp_prot_v04_fw_v03)
DEVICE_SNAPSHOT_TESTS(Emcr384PatchClamp_prot_v04_fw_v05)
DEVICE_SNAPSHOT_TESTS(Emcr384PatchClamp_prot_v05_fw_v06)

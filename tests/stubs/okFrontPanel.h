/*! Test stub of the Opal Kelly FrontPanel C++ API: just enough to compile e384commLib without the SDK.
 *  Every call fails or returns nothing, so no test can talk to real hardware by mistake.
 *  Exception: tests can register fake boards (okStub::boards) whose info flash block can be opened and read,
 *  so the original device-type detection can run. */
#ifndef OKFRONTPANEL_STUB_H
#define OKFRONTPANEL_STUB_H

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#define OK_API_VERSION_MAJOR 0
#define OK_API_VERSION_MINOR 0
#define OK_API_VERSION_MICRO 0
#define OK_API_VERSION_STRING "0.0.0-stub"

enum ok_ErrorCode { ok_NoError = 0, ok_Failed = -1, ok_Timeout = -2 };

inline bool okFrontPanel_CheckAPIVersion(int, int, int) { return false; }
inline const char *okFrontPanel_GetAPIVersionString() { return OK_API_VERSION_STRING; }

struct okTRegisterEntry {
    uint32_t address;
    uint32_t data;
};
using okTRegisterEntries = std::vector <okTRegisterEntry>;

namespace okStub {

/*! The first words of a board's info flash block: what OkProgrammer::getDeviceInfo reads */
struct BoardInfo {
    uint16_t version;
    uint16_t subversion;
    uint16_t fwMajor;
    uint16_t fwMinor;
    uint16_t fwPatch;
};

constexpr uint32_t kInfoAddress = 0x100000; /*!< OK_INFO_ADDRESS in okprogrammer.h */

/*! Fake boards by serial number; empty unless a test adds some */
inline std::map <std::string, BoardInfo> &boards() {
    static std::map <std::string, BoardInfo> registered;
    return registered;
}

}

class okCFrontPanel {
public:
    enum ErrorCode { NoError = 0, Failed = -1, DeviceNotOpen = -8 };

    int GetDeviceCount() { return 0; }
    std::string GetDeviceListSerial(int) { return ""; }
    ErrorCode OpenBySerial(std::string serial = "") {
        if (okStub::boards().count(serial) == 0) {
            return Failed;
        }
        openSerial = serial;
        return NoError;
    }
    bool IsOpen() { return false; }
    bool IsFrontPanelEnabled() { return false; }
    void Close() { openSerial.clear(); }
    ErrorCode ActivateTriggerIn(int, int) { return DeviceNotOpen; }
    ErrorCode WriteRegisters(const okTRegisterEntries &) { return DeviceNotOpen; }
    long ReadFromBlockPipeOut(int, int, long, unsigned char *) { return DeviceNotOpen; }
    ErrorCode FlashRead(uint32_t address, uint32_t length, uint8_t *buffer) {
        const auto board = okStub::boards().find(openSerial);
        if (board == okStub::boards().end() || address != okStub::kInfoAddress || length < sizeof(okStub::BoardInfo)) {
            return DeviceNotOpen;
        }
        std::memset(buffer, 0, length);
        std::memcpy(buffer, &board->second, sizeof(okStub::BoardInfo));
        return NoError;
    }

private:
    std::string openSerial;
};

namespace OpalKelly {
class FrontPanelManager {
public:
    explicit FrontPanelManager(const char * = "") {}
    virtual ~FrontPanelManager() = default;
    virtual void OnDeviceAdded(const char *serial) = 0;
    virtual void OnDeviceRemoved(const char *serial) = 0;
    int StartMonitoring() { return 0; }
    void StopMonitoring() {}
    void EnterMonitorLoop(int = 0) {}
    void ExitMonitorLoop(int = 0) {}
};
}

#endif

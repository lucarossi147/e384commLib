/*! Test stub of the Opal Kelly FrontPanel C++ API: just enough to compile e384commLib without the SDK.
 *  Every call fails or returns nothing, so no test can talk to real hardware by mistake. */
#ifndef OKFRONTPANEL_STUB_H
#define OKFRONTPANEL_STUB_H

#include <cstdint>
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

class okCFrontPanel {
public:
    enum ErrorCode { NoError = 0, Failed = -1, DeviceNotOpen = -8 };

    int GetDeviceCount() { return 0; }
    std::string GetDeviceListSerial(int) { return ""; }
    ErrorCode OpenBySerial(std::string = "") { return Failed; }
    bool IsOpen() { return false; }
    bool IsFrontPanelEnabled() { return false; }
    void Close() {}
    ErrorCode ActivateTriggerIn(int, int) { return DeviceNotOpen; }
    ErrorCode WriteRegisters(const okTRegisterEntries &) { return DeviceNotOpen; }
    long ReadFromBlockPipeOut(int, int, long, unsigned char *) { return DeviceNotOpen; }
    ErrorCode FlashRead(uint32_t, uint32_t, uint8_t *) { return DeviceNotOpen; }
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

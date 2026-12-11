#include "devicecatalogue.h"

#include <new>

#include "messagedispatcher.h"
#include "generated/device_headers.inc"

namespace {

template <typename Device>
MessageDispatcher *constructIn(void *memory, const std::string &deviceId) {
    return new (memory) Device(deviceId);
}

}

const std::vector <DeviceKind> &deviceCatalogue() {
#define DEVICE(Class) DeviceKind {#Class, sizeof(Class), alignof(Class), &constructIn <Class>},
    static const std::vector <DeviceKind> catalogue {
#include "generated/devices.inc"
    };
#undef DEVICE
    return catalogue;
}

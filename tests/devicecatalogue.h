#ifndef DEVICECATALOGUE_H
#define DEVICECATALOGUE_H

#include <cstddef>
#include <string>
#include <vector>

class MessageDispatcher;

/*! Every device class a factory can create (tests/generated/devices.inc), constructible by name.
 *  construct() builds the device in caller-provided memory of at least `size` bytes aligned to `align`. */
struct DeviceKind {
    std::string name;
    std::size_t size;
    std::size_t align;
    MessageDispatcher *(*construct)(void *memory, const std::string &deviceId);
};

const std::vector <DeviceKind> &deviceCatalogue();

#endif // DEVICECATALOGUE_H

#ifndef CODERFACTORY_H
#define CODERFACTORY_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "devicedescription.h"

class CommandCoder;

namespace devicedb {

/*! The coders of one role, laid out like the C++ member: elements in row-major order over \c shape
 *  (shape {} = a single coder, {n} = std::vector, {n, m} = std::vector of std::vector). */
struct CoderTree {
    std::vector <uint32_t> shape;
    std::vector <CommandCoder *> elements;
};

/*! \brief Builds every coder of a device from its specs, by role.
 *
 *  Parts of a MultiCoder (selector and value coders) are wrapped into the MultiCoder and do not appear on
 *  their own. Every coder created, parts included, is also appended to \p owned (MessageDispatcher::coders).
 *  \throws std::runtime_error on an inconsistent spec (unknown kind, missing scale, mismatched multi parts).
 */
std::map <std::string, CoderTree> buildCoders(const DeviceDescription &device, std::vector <CommandCoder *> &owned);

}

#endif // CODERFACTORY_H

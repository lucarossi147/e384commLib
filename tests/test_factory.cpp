/*! The factories: which device tuple (version, subversion, firmware) or device id selects which device type,
 *  and which class each device type builds. Recorded from the original factories (tests/generated/factory.inc)
 *  so the DB-driven lookup that replaces them can be checked against tests/golden/factory.txt. */
#include <string>

#include <gtest/gtest.h>

#include "goldenfile.h"
#include "emcrftdidevice.h"
#include "emcropalkellydevice.h"
#include "emcrudbdevice.h"

namespace {

std::string originalFactoryTables() {
    std::string text;
#define FACTORY_TUPLE(backend, version, subversion, firmware, type) \
    text += std::string("tuple ") + #backend + " " + std::to_string(static_cast <unsigned> (version)) + " " \
            + std::to_string(static_cast <unsigned> (subversion)) + " " + std::to_string(static_cast <unsigned> (firmware)) \
            + " -> " + std::to_string(static_cast <unsigned> (type)) + " " + #type + "\n";
#define FACTORY_ID(backend, id, type) \
    text += std::string("id ") + #backend + " " + id + " -> " + std::to_string(static_cast <unsigned> (type)) + " " + #type + "\n";
#define FACTORY_CASE(backend, type, cls) \
    text += std::string("class ") + #backend + " " + std::to_string(static_cast <unsigned> (type)) + " " + #type + " -> " + #cls + "\n";
#include "generated/factory.inc"
#undef FACTORY_TUPLE
#undef FACTORY_ID
#undef FACTORY_CASE
    return text;
}

}

TEST(Factory, TablesMatchTheOriginalFactories) {
    golden::expectMatches("factory.txt", originalFactoryTables());
}

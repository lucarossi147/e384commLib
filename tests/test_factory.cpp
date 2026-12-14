/*! The factories: which device tuple (version, subversion, firmware) or device id selects which device type,
 *  and which class each device type builds.
 *
 *  - factory.txt: the tables as written in the original factories (tests/generated/factory.inc).
 *  - factory_detection.txt: what the original detection code returns when it is actually run, so the
 *    lookup that replaces it is checked against behaviour, not against the scraped tables. */
#include <cstdio>
#include <string>
#include <vector>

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

namespace {

std::string result(ErrorCodes_t ret, DeviceTypes_t type) {
    char text[64];
    if (ret == Success) {
        std::snprintf(text, sizeof(text), "type %u", static_cast <unsigned> (type));
    } else {
        std::snprintf(text, sizeof(text), "error 0x%08X", static_cast <unsigned> (ret));
    }
    return text;
}

struct Tuple {
    unsigned version, subversion, firmware;
};

/*! Runs EmcrOpalKellyDevice::getDeviceType on a fake board. Every probe uses a new serial: the original
 *  caches device info per serial. */
std::string detectOpalKelly(const std::string &serial, Tuple t, uint16_t fwMinor = 7, uint16_t fwPatch = 9) {
    okStub::boards()[serial] = {static_cast <uint16_t> (t.version), static_cast <uint16_t> (t.subversion),
                                static_cast <uint16_t> (t.firmware), fwMinor, fwPatch};
    DeviceTypes_t type {};
    const auto ret = EmcrOpalKellyDevice::getDeviceType(serial, type);
    return "OpalKelly " + serial + " (" + std::to_string(t.version) + " " + std::to_string(t.subversion) + " "
           + std::to_string(t.firmware) + ") -> " + result(ret, type) + "\n";
}

std::vector <Tuple> opalKellyTuples() {
    std::vector <Tuple> tuples;
#define FACTORY_TUPLE(backend, version, subversion, firmware, type) \
    if (std::string(#backend) == "OpalKelly") { \
        tuples.push_back({static_cast <unsigned> (version), static_cast <unsigned> (subversion), static_cast <unsigned> (firmware)}); \
    }
#define FACTORY_ID(backend, id, type)
#define FACTORY_CASE(backend, type, cls)
#include "generated/factory.inc"
#undef FACTORY_TUPLE
#undef FACTORY_ID
#undef FACTORY_CASE
    return tuples;
}

std::vector <std::string> opalKellyIds() {
    std::vector <std::string> ids;
#define FACTORY_TUPLE(backend, version, subversion, firmware, type)
#define FACTORY_ID(backend, id, type) if (std::string(#backend) == "OpalKelly") { ids.push_back(id); }
#define FACTORY_CASE(backend, type, cls)
#include "generated/factory.inc"
#undef FACTORY_TUPLE
#undef FACTORY_ID
#undef FACTORY_CASE
    return ids;
}

std::string originalDetection() {
    std::string text;
    const Tuple unknown {0xFFFF, 0xFFFF, 0xFFFF};
    int n = 0;
    const auto serial = [&n] { return "OK" + std::to_string(n++); };

    /*! Every tuple of the table, with firmware minor/patch that the detection must ignore */
    for (const auto &t : opalKellyTuples()) {
        text += detectOpalKelly(serial(), t);
    }
    /*! The same firmware major with another minor/patch, and the next firmware major (unknown or another row) */
    for (const auto &t : opalKellyTuples()) {
        text += detectOpalKelly(serial(), t, 0, 0);
        text += detectOpalKelly(serial(), {t.version, t.subversion, t.firmware + 1});
    }
    /*! Ids that are mapped by id: an unknown tuple falls back to the id; a known tuple wins over the id */
    const auto tuples = opalKellyTuples();
    for (const auto &id : opalKellyIds()) {
        text += detectOpalKelly(id, unknown);
        if (!tuples.empty()) {
            text += detectOpalKelly(id + "", tuples.front()); /*!< same serial: cached, so the cache is recorded too */
        }
    }
    text += detectOpalKelly("UNKNOWN_SERIAL", unknown);
    text += detectOpalKelly("DEMO_SERIAL", unknown); /*!< "DEMO" prefix: a built-in fake tuple */

    /*! The library-load test fakes, checked before anything else */
    DeviceTypes_t type {};
    text += std::string("OpalKelly ") + OKY_LIB_TEST_FAKE_ID + " -> " + result(EmcrOpalKellyDevice::getDeviceType(OKY_LIB_TEST_FAKE_ID, type), type) + "\n";
    text += std::string("Ftdi ") + EMF_FTDI_LIB_TEST_FAKE_ID + " -> " + result(EmcrFtdiDevice::getDeviceType(EMF_FTDI_LIB_TEST_FAKE_ID, type), type) + "\n";
    text += std::string("Udb ") + UDB_CYUSB_LIB_TEST_FAKE_ID + " -> " + result(EmcrUdbDevice::getDeviceType(UDB_CYUSB_LIB_TEST_FAKE_ID, type), type) + "\n";
    text += std::string("Udb DEMO_SERIAL -> ") + result(EmcrUdbDevice::getDeviceType("DEMO_SERIAL", type), type) + "\n";
    return text;
}

}

/*! Not covered here (no stub for their hardware reads): FTDI EEPROM tuples and UDB vendor-request tuples.
 *  Their matching loop is the same first-row-wins scan as Opal Kelly's; the tables are in factory.txt. */
TEST(Factory, DetectionMatchesTheOriginalCode) {
    golden::expectMatches("factory_detection.txt", originalDetection());
}

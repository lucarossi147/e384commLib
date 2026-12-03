#ifndef DEVICEDESCRIPTION_H
#define DEVICEDESCRIPTION_H

/*! \file devicedescription.h
 *  \brief A device as described by the embedded device database, as plain values.
 *
 *  devicedb::load() runs the embedded SQL (src/devicedb/schema.sql and the device's own file in
 *  src/devicedb/devices) in an in-memory SQLite database and reads it back into these structs. Nothing here
 *  knows about MessageDispatcher: MessageDispatcher::applyDeviceDescription() maps the values onto members.
 */

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "e384commlib_global.h"

#ifndef E384COMMLIB_LABVIEW_WRAPPER
using namespace e384CommLib;
#endif

namespace devicedb {

/*! Ranges, filters and defaults of one side (stimulus or readout) of a clamping configuration */
struct SignalPath {
    std::vector <RangedMeasurement_t> ranges;
    uint16_t defaultRange = 0;
    std::vector <Measurement_t> filters;
    uint16_t defaultFilter = 0;
    std::map <uint16_t, uint16_t> adcFilterMap; /*!< Sampling rate index -> filter index (readout only); 0xFFFF = no filter */
};

/*! One clamping modality the device offers */
struct ClampingConfiguration {
    ClampingModality_t modality = UNDEFINED_CLAMP;
    bool isDefault = false;
    std::optional <SignalPath> stimulus; /*!< Empty for zero current clamp */
    SignalPath readout;
};

struct SamplingRate {
    Measurement_t rate;
    Measurement_t integrationStep;
    uint32_t mode = 0; /*!< sr2srm: sampling mode, or clock divider index on devices with clock dividers */
};

struct CoderAxis {
    std::string kind; /*!< current_channel, range, protocol_item, item, ... */
    uint32_t size = 1;
    uint32_t bitStride = 0;
};

/*! DoubleCoder::CoderConfig_t scaling */
struct DoubleScale {
    double resolution = 1.0;
    double minValue = 0.0;
    double maxValue = 0.0;
};

/*! A family of coders: element i of the axes is at bit initialWord*16 + initialBit + sum(index_k * bitStride_k) */
struct CoderSpec {
    std::string role; /*!< The MessageDispatcher member it is bound to, e.g. "pipetteCapEnCompensationCoders" */
    std::string kind; /*!< The C++ class, e.g. "BoolArrayCoder" */
    uint16_t initialWord = 0;
    uint16_t initialBit = 0;
    uint16_t bitsNum = 0;
    std::vector <CoderAxis> axes;    /*!< Outermost first, like the C++ vector nesting */
    std::vector <DoubleScale> scales; /*!< Double coders: one per range (indexed by the 'range' axis) */
    std::vector <uint64_t> map;       /*!< BoolRandomArrayCoder: addMapItem values, in order */
};

/*! A MultiCoder per element of its selector: the selector picks the range, the value coder (same axes plus a
 *  trailing 'range' axis) encodes the value */
struct MultiCoderSpec {
    std::string role;
    std::string selectorRole;
    std::string valueRole;
    std::vector <double> thresholds;
};

struct DeviceDescription {
    std::string name;
    uint16_t boards = 1;
    uint16_t channelsPerBoard = 1;

    std::vector <ClampingConfiguration> clampingConfigurations; /*!< In display order */
    std::map <std::string, std::vector <RangedMeasurement_t> > parameterRanges; /*!< By parameter id, e.g. "membrane_tau" */

    std::vector <SamplingRate> samplingRates; /*!< In display order */
    uint16_t defaultSamplingRate = 0;
    std::vector <uint32_t> clockDividers;

    std::vector <CoderSpec> coders;
    std::vector <MultiCoderSpec> multiCoders;

    uint32_t channels() const { return static_cast <uint32_t> (boards)*channelsPerBoard; }
};

/*! \brief Loads the device whose C++ class is \p cppClass from the embedded database.
 *  \throws std::runtime_error if the database has no such device or is inconsistent (a programming error:
 *  the embedded data is checked by the tests). */
DeviceDescription load(const std::string &cppClass);

/*! The SQL embedded at build time: the schema, then one script per device keyed by lowercase class name */
struct EmbeddedSql {
    std::string schema;
    std::map <std::string, std::string> devices;
};
const EmbeddedSql &embeddedSql();

}

#endif // DEVICEDESCRIPTION_H

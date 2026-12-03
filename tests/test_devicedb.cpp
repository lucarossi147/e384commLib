/*! Unit tests of the device database layer: devicedb::load() and devicedb::buildCoders(). */
#include <cmath>
#include <stdexcept>

#include <gtest/gtest.h>

#include "coderfactory.h"
#include "commandcoder.h"
#include "devicedescription.h"

using namespace devicedb;

namespace {

const DeviceDescription &patchClamp() {
    static const DeviceDescription device = load("Emcr384PatchClamp_prot_v04_fw_v04");
    return device;
}

/*! Bits written by encoding \p value with \p coder into an empty status, as (word, word value) pairs */
std::vector <std::pair <uint32_t, uint16_t> > written(CommandCoder *coder, uint64_t value) {
    CommandStatus status;
    status.init(64);
    if (auto *b = dynamic_cast <BoolCoder *> (coder)) {
        b->encode(value, &status);
    }
    std::vector <std::pair <uint32_t, uint16_t> > words;
    for (uint32_t w = 0; w < 64; w++) {
        if (status.encodingWords[w] != 0) {
            words.push_back({w, status.encodingWords[w]});
        }
    }
    return words;
}

double encodeDouble(CommandCoder *coder, double value) {
    CommandStatus status;
    status.init(64);
    return dynamic_cast <DoubleCoder *> (coder)->encode(value, &status);
}

struct Owned {
    std::vector <CommandCoder *> coders;
    ~Owned() {
        for (auto *coder : coders) {
            delete coder;
        }
    }
};

CoderSpec boolSpec(std::string role, uint16_t word, uint16_t bit, uint16_t bits, std::vector <CoderAxis> axes = {}) {
    CoderSpec spec;
    spec.role = std::move(role);
    spec.kind = "BoolArrayCoder";
    spec.initialWord = word;
    spec.initialBit = bit;
    spec.bitsNum = bits;
    spec.axes = std::move(axes);
    return spec;
}

}

/* --- load -------------------------------------------------------------------------------------------------- */

TEST(DeviceDbLoad, ReadsIdentityAndLayout) {
    EXPECT_EQ(patchClamp().name, "384PatchClamp");
    EXPECT_EQ(patchClamp().boards, 24);
    EXPECT_EQ(patchClamp().channelsPerBoard, 16);
    EXPECT_EQ(patchClamp().channels(), 384u);
}

TEST(DeviceDbLoad, ReadsClampingConfigurationsInDisplayOrder) {
    const auto &configurations = patchClamp().clampingConfigurations;
    ASSERT_EQ(configurations.size(), 2u);
    EXPECT_EQ(configurations[0].modality, VOLTAGE_CLAMP);
    EXPECT_TRUE(configurations[0].isDefault);
    EXPECT_EQ(configurations[1].modality, CURRENT_CLAMP);
    EXPECT_FALSE(configurations[1].isDefault);
}

TEST(DeviceDbLoad, ConvertsRangesToLibraryUnits) {
    const auto &readout = patchClamp().clampingConfigurations[0].readout;
    ASSERT_EQ(readout.ranges.size(), 4u);
    EXPECT_EQ(readout.ranges[0].min, -10.0);
    EXPECT_EQ(readout.ranges[0].max, 10.0);
    EXPECT_EQ(readout.ranges[0].step, 10.0/32768.0);
    EXPECT_EQ(readout.ranges[0].prefix, UnitPfxNano);
    EXPECT_EQ(readout.ranges[0].unit, "A");
}

TEST(DeviceDbLoad, ReadsFiltersDefaultsAndAdcMap) {
    const auto &vc = patchClamp().clampingConfigurations[0];
    ASSERT_TRUE(vc.stimulus.has_value());
    EXPECT_EQ(vc.stimulus->filters.size(), 3u);
    EXPECT_EQ(vc.stimulus->filters[2].value, 35.0);
    EXPECT_EQ(vc.stimulus->filters[2].prefix, UnitPfxKilo);
    EXPECT_EQ(vc.stimulus->filters[2].unit, "Hz");
    EXPECT_TRUE(vc.stimulus->adcFilterMap.empty());
    EXPECT_EQ(vc.readout.adcFilterMap, (std::map <uint16_t, uint16_t> {{0, 1}, {1, 2}, {2, 4}, {3, 5}, {4, 6}}));
}

TEST(DeviceDbLoad, ReadsParameterRanges) {
    const auto &parameters = patchClamp().parameterRanges;
    EXPECT_EQ(parameters.size(), 14u);
    EXPECT_EQ(parameters.at("pipette_capacitance").size(), 4u);
    EXPECT_EQ(parameters.at("rs_correction").front().unit, "Ohm");
    EXPECT_EQ(parameters.at("rs_correction").front().prefix, UnitPfxMega);
    EXPECT_EQ(parameters.at("rs_prediction_gain").front().unit, "");
}

TEST(DeviceDbLoad, ReadsSamplingRates) {
    const auto &rates = patchClamp().samplingRates;
    ASSERT_EQ(rates.size(), 5u);
    EXPECT_EQ(patchClamp().defaultSamplingRate, 0);
    EXPECT_EQ(rates[4].rate.value, 80.0);
    EXPECT_EQ(rates[4].integrationStep.value, 12.5);
    EXPECT_EQ(rates[4].integrationStep.prefix, UnitPfxMicro);
    EXPECT_EQ(rates[4].integrationStep.unit, "s");
    EXPECT_TRUE(patchClamp().clockDividers.empty());
}

TEST(DeviceDbLoad, ReadsCodersAndMultiCoders) {
    EXPECT_EQ(patchClamp().coders.size(), 74u);
    ASSERT_EQ(patchClamp().multiCoders.size(), 4u);
    const auto &cfast = patchClamp().multiCoders[0];
    EXPECT_EQ(cfast.role, "pipetteCapValCompensationMultiCoders");
    EXPECT_EQ(cfast.selectorRole, "pipetteCapValCompensationMultiCoders.range");
    EXPECT_EQ(cfast.thresholds.size(), 3u);
}

TEST(DeviceDbLoad, UnknownDeviceThrows) {
    EXPECT_THROW(load("NoSuchDevice"), std::runtime_error);
}

TEST(DeviceDbLoad, IsCaseInsensitiveOnTheFileNameOnly) {
    /*! The file is found by lowercase name, but the definition must match the exact class name */
    EXPECT_THROW(load("EMCR384PATCHCLAMP_PROT_V04_FW_V04"), std::runtime_error);
}

/* --- buildCoders ------------------------------------------------------------------------------------------- */

TEST(DeviceDbCoders, PacksElementsAcrossWords) {
    DeviceDescription device;
    device.coders = {boolSpec("bits", 2, 14, 1, {{"current_channel", 4, 1}})};
    Owned owned;
    const auto trees = buildCoders(device, owned.coders);
    const auto &tree = trees.at("bits");
    EXPECT_EQ(tree.shape, std::vector <uint32_t> {4});
    ASSERT_EQ(tree.elements.size(), 4u);
    EXPECT_EQ(written(tree.elements[0], 1), (std::vector <std::pair <uint32_t, uint16_t> > {{2, 0x4000}}));
    EXPECT_EQ(written(tree.elements[1], 1), (std::vector <std::pair <uint32_t, uint16_t> > {{2, 0x8000}}));
    EXPECT_EQ(written(tree.elements[2], 1), (std::vector <std::pair <uint32_t, uint16_t> > {{3, 0x0001}}));
    EXPECT_EQ(owned.coders.size(), 4u);
}

TEST(DeviceDbCoders, TwoAxesAreRowMajor) {
    DeviceDescription device;
    device.coders = {boolSpec("grid", 0, 0, 1, {{"item", 2, 16}, {"current_channel", 3, 1}})};
    Owned owned;
    const auto trees = buildCoders(device, owned.coders);
    const auto &tree = trees.at("grid");
    EXPECT_EQ(tree.shape, (std::vector <uint32_t> {2, 3}));
    EXPECT_EQ(written(tree.elements[4], 1), (std::vector <std::pair <uint32_t, uint16_t> > {{1, 0x0002}}));
}

TEST(DeviceDbCoders, RandomCoderUsesItsMap) {
    DeviceDescription device;
    auto spec = boolSpec("filter", 1, 4, 4);
    spec.kind = "BoolRandomArrayCoder";
    spec.map = {0, 2, 3};
    device.coders = {spec};
    Owned owned;
    const auto trees = buildCoders(device, owned.coders);
    const auto &tree = trees.at("filter");
    EXPECT_EQ(written(tree.elements[0], 1), (std::vector <std::pair <uint32_t, uint16_t> > {{1, 2 << 4}}));
}

TEST(DeviceDbCoders, DoubleCoderTakesTheScaleOfItsRange) {
    DeviceDescription device;
    CoderSpec spec;
    spec.role = "tuner";
    spec.kind = "DoubleTwosCompCoder";
    spec.bitsNum = 16;
    spec.axes = {{"range", 2, 0}};
    spec.scales = {{1.0, -10.0, 10.0}, {0.5, -100.0, 100.0}};
    device.coders = {spec};
    Owned owned;
    const auto trees = buildCoders(device, owned.coders);
    const auto &tree = trees.at("tuner");
    EXPECT_EQ(encodeDouble(tree.elements[0], 1000.0), 10.0);
    EXPECT_EQ(encodeDouble(tree.elements[1], 1000.0), 100.0);
    EXPECT_EQ(encodeDouble(tree.elements[1], 0.7), 0.5);
}

TEST(DeviceDbCoders, MissingScaleThrows) {
    DeviceDescription device;
    CoderSpec spec;
    spec.role = "tuner";
    spec.kind = "DoubleOffsetBinaryCoder";
    spec.bitsNum = 8;
    spec.axes = {{"range", 2, 0}};
    spec.scales = {{1.0, 0.0, 10.0}};
    device.coders = {spec};
    Owned owned;
    EXPECT_THROW(buildCoders(device, owned.coders), std::runtime_error);
}

TEST(DeviceDbCoders, UnknownKindThrows) {
    DeviceDescription device;
    auto spec = boolSpec("odd", 0, 0, 1);
    spec.kind = "NoSuchCoder";
    device.coders = {spec};
    Owned owned;
    EXPECT_THROW(buildCoders(device, owned.coders), std::runtime_error);
}

namespace {

DeviceDescription multiDevice(uint32_t valueRanges) {
    DeviceDescription device;
    CoderSpec value;
    value.role = "cap.value";
    value.kind = "DoubleOffsetBinaryCoder";
    value.bitsNum = 6;
    value.axes = {{"current_channel", 2, 8}, {"range", valueRanges, 0}};
    value.scales = {{1.0, 1.0, 64.0}, {2.0, 2.0, 128.0}};
    device.coders = {boolSpec("cap.range", 0, 6, 2, {{"current_channel", 2, 8}}), value};
    device.multiCoders = {{"cap", "cap.range", "cap.value", {65.0}}};
    return device;
}

}

TEST(DeviceDbCoders, MultiCoderWrapsItsParts) {
    Owned owned;
    const auto trees = buildCoders(multiDevice(2), owned.coders);
    EXPECT_EQ(trees.count("cap.range"), 0u);
    EXPECT_EQ(trees.count("cap.value"), 0u);
    const auto &tree = trees.at("cap");
    EXPECT_EQ(tree.shape, std::vector <uint32_t> {2});
    EXPECT_EQ(owned.coders.size(), 2u+4u+2u); /*!< selectors, values, multis */

    MultiCoder::CoderConfig_t config;
    dynamic_cast <MultiCoder *> (tree.elements[1])->getConfig(config);
    EXPECT_EQ(config.thresholdVector, std::vector <double> {65.0});
    ASSERT_EQ(config.doubleCoderVector.size(), 2u);
    EXPECT_EQ(written(config.boolCoder, 3), (std::vector <std::pair <uint32_t, uint16_t> > {{0, 0xC000}}));
}

TEST(DeviceDbCoders, MultiCoderNeedsOneValueRangePerThresholdPlusOne) {
    Owned owned;
    EXPECT_THROW(buildCoders(multiDevice(1), owned.coders), std::runtime_error);
}

TEST(DeviceDbCoders, MultiCoderNeedsItsParts) {
    auto device = multiDevice(2);
    device.multiCoders[0].selectorRole = "missing";
    Owned owned;
    EXPECT_THROW(buildCoders(device, owned.coders), std::runtime_error);
}

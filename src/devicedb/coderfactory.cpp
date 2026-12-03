#include "coderfactory.h"

#include <functional>
#include <numeric>
#include <stdexcept>

#include "commandcoder.h"

namespace devicedb {

namespace {

[[noreturn]] void fail(const std::string &role, const std::string &what) {
    throw std::runtime_error("device database: coder " + role + ": " + what);
}

const DoubleScale &scale(const CoderSpec &spec, uint32_t rangeIdx) {
    if (rangeIdx >= spec.scales.size()) {
        fail(spec.role, "no scale for range " + std::to_string(rangeIdx));
    }
    return spec.scales[rangeIdx];
}

CommandCoder *makeCoder(const CoderSpec &spec, uint32_t absoluteBit, uint32_t rangeIdx) {
    const uint16_t word = absoluteBit/CMC_BITS_PER_WORD;
    const uint16_t bit = absoluteBit%CMC_BITS_PER_WORD;

    const BoolCoder::CoderConfig_t boolConfig = {word, bit, spec.bitsNum};
    if (spec.kind == "BoolArrayCoder") {
        return new BoolArrayCoder(boolConfig);
    }
    if (spec.kind == "BoolNegatedArrayCoder") {
        return new BoolNegatedArrayCoder(boolConfig);
    }
    if (spec.kind == "BoolOneHotCoder") {
        return new BoolOneHotCoder(boolConfig);
    }
    if (spec.kind == "BoolRandomArrayCoder") {
        auto *coder = new BoolRandomArrayCoder(boolConfig);
        for (const auto to : spec.map) {
            coder->addMapItem(to);
        }
        return coder;
    }
    if (spec.kind == "FloatCoder") {
        return new FloatCoder(FloatCoder::CoderConfig_t{word, bit});
    }

    const auto &s = scale(spec, rangeIdx);
    DoubleCoder::CoderConfig_t doubleConfig;
    doubleConfig.initialWord = word;
    doubleConfig.initialBit = bit;
    doubleConfig.bitsNum = spec.bitsNum;
    doubleConfig.resolution = s.resolution;
    doubleConfig.minValue = s.minValue;
    doubleConfig.maxValue = s.maxValue;
    if (spec.kind == "DoubleTwosCompCoder") {
        return new DoubleTwosCompCoder(doubleConfig);
    }
    if (spec.kind == "DoubleOffsetBinaryCoder") {
        return new DoubleOffsetBinaryCoder(doubleConfig);
    }
    if (spec.kind == "DoubleSignAbsCoder") {
        return new DoubleSignAbsCoder(doubleConfig);
    }
    fail(spec.role, "unknown kind " + spec.kind);
}

/*! All the elements of a coder family, row-major over its axes (the first axis is the outermost) */
CoderTree buildTree(const CoderSpec &spec, std::vector <CommandCoder *> &owned) {
    CoderTree tree;
    for (const auto &axis : spec.axes) {
        tree.shape.push_back(axis.size);
    }
    const uint32_t count = std::accumulate(tree.shape.begin(), tree.shape.end(), 1u, std::multiplies <uint32_t> ());

    for (uint32_t n = 0; n < count; n++) {
        uint32_t offset = 0;
        uint32_t rangeIdx = 0;
        uint32_t rest = n;
        for (size_t k = spec.axes.size(); k-- > 0;) {
            const uint32_t index = rest%spec.axes[k].size;
            rest /= spec.axes[k].size;
            offset += index*spec.axes[k].bitStride;
            if (spec.axes[k].kind == "range") {
                rangeIdx = index;
            }
        }
        auto *coder = makeCoder(spec, spec.initialWord*CMC_BITS_PER_WORD+spec.initialBit+offset, rangeIdx);
        owned.push_back(coder);
        tree.elements.push_back(coder);
    }
    return tree;
}

template <typename T>
T *as(CommandCoder *coder, const std::string &role) {
    auto *cast = dynamic_cast <T *> (coder);
    if (cast == nullptr) {
        fail(role, "has the wrong kind for a MultiCoder part");
    }
    return cast;
}

CoderTree extract(std::map <std::string, CoderTree> &trees, const std::string &role) {
    const auto it = trees.find(role);
    if (it == trees.end()) {
        fail(role, "missing");
    }
    CoderTree tree = std::move(it->second);
    trees.erase(it);
    return tree;
}

/*! One MultiCoder per selector element; its value coders are the trailing 'range' axis of the value tree */
CoderTree buildMultiTree(const MultiCoderSpec &spec, std::map <std::string, CoderTree> &trees,
                         std::vector <CommandCoder *> &owned) {
    const CoderTree selector = extract(trees, spec.selectorRole);
    const CoderTree value = extract(trees, spec.valueRole);

    auto expectedShape = selector.shape;
    expectedShape.push_back(spec.thresholds.size()+1);
    if (value.shape != expectedShape) {
        fail(spec.role, "value coders must have the selector's axes plus one range per threshold + 1");
    }
    const size_t ranges = expectedShape.back();

    CoderTree tree{selector.shape, {}};
    for (size_t i = 0; i < selector.elements.size(); i++) {
        MultiCoder::CoderConfig_t config;
        config.boolCoder = as <BoolArrayCoder> (selector.elements[i], spec.selectorRole);
        for (size_t r = 0; r < ranges; r++) {
            config.doubleCoderVector.push_back(as <DoubleCoder> (value.elements[i*ranges+r], spec.valueRole));
        }
        config.thresholdVector = spec.thresholds;
        auto *multi = new MultiCoder(config);
        owned.push_back(multi);
        tree.elements.push_back(multi);
    }
    return tree;
}

}

std::map <std::string, CoderTree> buildCoders(const DeviceDescription &device, std::vector <CommandCoder *> &owned) {
    std::map <std::string, CoderTree> trees;
    for (const auto &spec : device.coders) {
        trees[spec.role] = buildTree(spec, owned);
    }
    for (const auto &spec : device.multiCoders) {
        trees[spec.role] = buildMultiTree(spec, trees, owned);
    }
    return trees;
}

}

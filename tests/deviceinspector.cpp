#include "deviceinspector.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "commandcoder.h"
#include "messagedispatcher.h"

namespace {

/* ---------------------------------------------------------------------------------------------------------------- */
/*  Values -> text                                                                                                 */
/* ---------------------------------------------------------------------------------------------------------------- */

std::string number(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.17g", value); /*!< Round-trips every double */
    return buffer;
}

std::string describe(const std::string &value) { return "\"" + value + "\""; }

std::string describe(const Measurement_t &m) {
    return number(m.value) + " " + std::to_string(m.prefix) + " " + m.unit;
}

std::string describe(const RangedMeasurement_t &r) {
    return "[" + number(r.min) + ", " + number(r.max) + "] step " + number(r.step) + " "
            + std::to_string(r.prefix) + " " + r.unit;
}

std::string describe(const CompensationControl_t &c) {
    return "implemented " + std::to_string(c.implemented) + " [" + number(c.min) + ", " + number(c.max)
            + "] compensable [" + number(c.minCompensable) + ", " + number(c.maxCompensable) + "] steps "
            + number(c.steps) + " step " + number(c.step) + " decimals " + std::to_string(c.decimals)
            + " value " + number(c.value) + " " + std::to_string(c.prefix) + " " + c.unit + " " + describe(c.name);
}

std::string describe(const ChannelSources_t &s) {
    return std::to_string(s.VoltageFromVoltageClamp) + " " + std::to_string(s.CurrentFromVoltageClamp) + " "
            + std::to_string(s.VoltageFromCurrentClamp) + " " + std::to_string(s.CurrentFromCurrentClamp) + " "
            + std::to_string(s.VoltageFromDynamicClamp) + " " + std::to_string(s.CurrentFromDynamicClamp) + " "
            + std::to_string(s.VoltageFromVoltagePlusDynamicClamp) + " "
            + std::to_string(s.CurrentFromCurrentPlusDynamicClamp);
}

template <typename T>
std::enable_if_t <std::is_arithmetic_v <T> || std::is_enum_v <T>, std::string> describe(T value) {
    if constexpr (std::is_floating_point_v <T>) {
        return number(value);
    } else {
        return std::to_string(static_cast <long long> (value));
    }
}

}

/* ---------------------------------------------------------------------------------------------------------------- */
/*  Coders -> text (friend access: layout and scaling as stored, not as guessed from outside)                     */
/* ---------------------------------------------------------------------------------------------------------------- */

namespace {

std::string kind(const CommandCoder *c) {
    if (dynamic_cast <const MultiCoder *> (c)) return "MultiCoder";
    if (dynamic_cast <const FloatCoder *> (c)) return "FloatCoder";
    if (dynamic_cast <const DoubleTwosCompCoder *> (c)) return "DoubleTwosCompCoder";
    if (dynamic_cast <const DoubleOffsetBinaryCoder *> (c)) return "DoubleOffsetBinaryCoder";
    if (dynamic_cast <const DoubleSignAbsCoder *> (c)) return "DoubleSignAbsCoder";
    if (dynamic_cast <const BoolNegatedArrayCoder *> (c)) return "BoolNegatedArrayCoder";
    if (dynamic_cast <const BoolRandomArrayCoder *> (c)) return "BoolRandomArrayCoder";
    if (dynamic_cast <const BoolArrayCoder *> (c)) return "BoolArrayCoder";
    if (dynamic_cast <const BoolOneHotCoder *> (c)) return "BoolOneHotCoder";
    return "UnknownCoder";
}

std::string uintList(const std::vector <uint16_t> &values) {
    std::string text;
    for (auto v : values) {
        text += (text.empty() ? "" : ",") + std::to_string(v);
    }
    return text;
}

}

std::string DeviceInspector::layout(const CommandCoder *c) {
    return "word " + std::to_string(c->initialWord) + " bits " + std::to_string(c->bitsNum)
            + " words " + std::to_string(c->wordsNum) + " offsets " + uintList(c->bitOffsets)
            + " masks " + uintList(c->bitMasks);
}

namespace {
/*! Coders already rendered through a named member during the current snapshot */
std::set <const CommandCoder *> namedCoders;
}

void DeviceInspector::coder(Lines &lines, const std::string &name, const CommandCoder *c) {
    namedCoders.insert(c);
    if (c == nullptr) {
        lines.push_back(name + " = null");
        return;
    }
    if (auto multi = dynamic_cast <const MultiCoder *> (c)) {
        MultiCoder::CoderConfig_t config;
        const_cast <MultiCoder *> (multi)->getConfig(config); /*!< getConfig only reads, but is not const */
        lines.push_back(name + " = MultiCoder");
        coder(lines, name + ".selector", config.boolCoder);
        for (size_t i = 0; i < config.doubleCoderVector.size(); i++) {
            coder(lines, name + ".value[" + std::to_string(i) + "]", config.doubleCoderVector[i]);
        }
        for (size_t i = 0; i < config.thresholdVector.size(); i++) {
            lines.push_back(name + ".threshold[" + std::to_string(i) + "] = " + number(config.thresholdVector[i]));
        }
        return;
    }
    std::string text = kind(c) + " " + layout(c);
    if (auto random = dynamic_cast <const BoolRandomArrayCoder *> (c)) {
        std::string map;
        for (auto to : random->tos) {
            map += (map.empty() ? "" : ",") + std::to_string(to);
        }
        text += " map " + map + " size " + std::to_string(random->toNum);
    }
    if (auto d = dynamic_cast <const DoubleCoder *> (c)) {
        text += " resolution " + number(d->resolution) + " min " + number(d->minValue) + " max "
                + number(d->maxValue) + " inverted " + std::to_string(d->invertedScale);
    }
    lines.push_back(name + " = " + text);
}

template <typename T>
void DeviceInspector::put(Lines &lines, const std::string &name, const T &value) {
    if constexpr (std::is_pointer_v <T>) {
        coder(lines, name, value);
    } else {
        lines.push_back(name + " = " + describe(value));
    }
}

template <typename T>
void DeviceInspector::put(Lines &lines, const std::string &name, const std::vector <T> &values) {
    lines.push_back(name + ".size = " + std::to_string(values.size()));
    for (size_t i = 0; i < values.size(); i++) {
        put(lines, name + "[" + std::to_string(i) + "]", static_cast <T> (values[i]));
    }
}

template <typename K, typename V>
void DeviceInspector::put(Lines &lines, const std::string &name, const std::unordered_map <K, V> &values) {
    const std::map <K, V> sorted(values.begin(), values.end());
    lines.push_back(name + ".size = " + std::to_string(sorted.size()));
    for (const auto &[key, value] : sorted) {
        put(lines, name + "[" + std::to_string(key) + "]", value);
    }
}

#define FIELD(member) put(lines, #member, d.member)

std::string DeviceInspector::snapshot(const MessageDispatcher &d) {
    Lines lines;
    namedCoders.clear();

    /*! Identity and layout */
    FIELD(deviceName);
    FIELD(voltageChannelsNum);
    FIELD(currentChannelsNum);
    FIELD(gpChannelsNum);
    FIELD(totalChannelsNum);
    FIELD(stimulusBlockSize);
    FIELD(totalBoardsNum);
    FIELD(channelsPerBoard);
    FIELD(temperatureChannelsNum);
    FIELD(temperatureChannelsNames);
    FIELD(temperatureChannelsRanges);

    /*! Communication */
    FIELD(packetsPerFrame);
    FIELD(rxSyncWord);
    FIELD(motherboardBootTime_s);
    FIELD(fwSize_B);
    FIELD(rxMaxWords);
    FIELD(maxInputDataLoadSize);
    FIELD(txDataWords);
    FIELD(txMaxWords);
    FIELD(txMaxRegs);
    FIELD(rxWordOffsets);
    FIELD(rxWordLengths);
    FIELD(onTimeHwFlag);
    FIELD(onTimeRange);
    FIELD(canDoEpisodic);
    FIELD(properHeaderPackets);
    FIELD(stateArrayReactionTimeRange);

    /*! Protocols */
    FIELD(protocolMaxItemsNum);
    FIELD(protocolWordOffset);
    FIELD(protocolItemsWordsNum);
    FIELD(protocolFpgaClockFrequencyHz);
    FIELD(voltageProtocolStepImplemented);
    FIELD(voltageProtocolRampImplemented);
    FIELD(voltageProtocolSinImplemented);
    FIELD(currentProtocolStepImplemented);
    FIELD(currentProtocolRampImplemented);
    FIELD(currentProtocolSinImplemented);
    FIELD(protocolTimeRange);
    FIELD(positiveProtocolTimeRange);
    FIELD(zapDurationRange);

    /*! Clamping modalities, ranges and filters */
    FIELD(clampingModalitiesNum);
    FIELD(clampingModalitiesArray);
    FIELD(defaultClampingModalityIdx);
    FIELD(availableVoltageSourcesIdxs);
    FIELD(availableCurrentSourcesIdxs);
    FIELD(independentVcCurrentRanges);
    FIELD(independentCcVoltageRanges);
    FIELD(vcCurrentRangesNum);
    FIELD(vcCurrentRangesArray);
    FIELD(defaultVcCurrentRangeIdxs);
    FIELD(vcVoltageRangesNum);
    FIELD(vcVoltageRangesArray);
    FIELD(defaultVcVoltageRangeIdx);
    FIELD(liquidJunctionRangesNum);
    FIELD(liquidJunctionRangesArray);
    FIELD(defaultLiquidJunctionRangeIdx);
    FIELD(ccCurrentRangesNum);
    FIELD(ccCurrentRangesArray);
    FIELD(defaultCcCurrentRangeIdx);
    FIELD(ccVoltageRangesNum);
    FIELD(ccVoltageRangesArray);
    FIELD(defaultCcVoltageRangeIdx);
    FIELD(gpRangesNum);
    FIELD(gpRangesArray);
    FIELD(defaultGpRangeIdx);
    FIELD(vcCurrentFiltersNum);
    FIELD(vcCurrentFiltersArray);
    FIELD(defaultVcCurrentFilterIdx);
    FIELD(vcVoltageFiltersNum);
    FIELD(vcVoltageFiltersArray);
    FIELD(defaultVcVoltageFilterIdx);
    FIELD(ccCurrentFiltersNum);
    FIELD(ccCurrentFiltersArray);
    FIELD(defaultCcCurrentFilterIdx);
    FIELD(ccVoltageFiltersNum);
    FIELD(ccVoltageFiltersArray);
    FIELD(defaultCcVoltageFilterIdx);

    /*! Sampling */
    FIELD(samplingRatesNum);
    FIELD(sr2srm);
    FIELD(realSamplingRatesArray);
    FIELD(integrationStepArray);
    FIELD(defaultSamplingRateIdx);
    FIELD(sr2LpfVcCurrentMap);
    FIELD(sr2LpfCcVoltageMap);
    FIELD(clockDividersArray);

    /*! Tuners and calibration */
    FIELD(defaultVoltageHoldTuner);
    FIELD(defaultCurrentHoldTuner);
    FIELD(defaultVoltageHalfTuner);
    FIELD(defaultCurrentHalfTuner);
    FIELD(defaultVInitRampTuner);
    FIELD(defaultVFinalRampTuner);
    FIELD(defaultTRampTuner);
    FIELD(rRShuntConductanceCalibRange);
    FIELD(calibCcCurrentGainRange);
    FIELD(calibCcCurrentOffsetRanges);
    FIELD(calibVcVoltageGainRange);
    FIELD(calibVcVoltageOffsetRanges);
    FIELD(calibVcCurrentGainRange);
    FIELD(calibVcCurrentOffsetRanges);
    FIELD(calibCcVoltageGainRange);
    FIELD(calibCcVoltageOffsetRanges);

    /*! Compensations */
    FIELD(rsCorrBwArray);
    FIELD(defaultRsCorrBwIdx);
    FIELD(pipetteCapacitanceRange);
    FIELD(ccPipetteCapacitanceRange);
    FIELD(membraneCapValueRange);
    FIELD(membraneCapTauValueRange);
    FIELD(rsCorrValueRange);
    FIELD(rsPredGainRange);
    FIELD(rsPredTauRange);
    for (int param = 0; param < MessageDispatcher::CompensationUserParamsNum; param++) {
        put(lines, "compensationControls[" + std::to_string(param) + "]", d.compensationControls[param]);
    }
    FIELD(defaultUserDomainParams);
    FIELD(membraneCapValueInjCapacitance);
    put(lines, "compensationOptionStrings.size", d.compensationOptionStrings.size());
    for (size_t i = 0; i < d.compensationOptionStrings.size(); i++) {
        put(lines, "compensationOptionStrings[" + std::to_string(i) + "]", d.compensationOptionStrings[i]);
    }
    put(lines, "compValueMatrix.size", d.compValueMatrix.size());
    for (int type = 0; type < MessageDispatcher::CompensationTypesNum; type++) {
        put(lines, "compensationsEnableFlags[" + std::to_string(type) + "].size", d.compensationsEnableFlags[type].size());
    }

    /*! Custom controls */
    FIELD(customFlagsNum);
    FIELD(customFlagsNames);
    FIELD(customOptionsNum);
    FIELD(customOptionsNames);
    FIELD(customDoublesNum);
    FIELD(customDoublesNames);
    FIELD(customDoublesRanges);

    /*! Coders */
    FIELD(asicResetCoder); FIELD(fpgaResetCoder); FIELD(overHeatingModeCoder); FIELD(clampingModeCoder);
    FIELD(vcCurrentRangeCoders); FIELD(vcVoltageRangeCoders); FIELD(ccCurrentRangeCoders); FIELD(ccVoltageRangeCoders);
    FIELD(vcCurrentFilterCoder); FIELD(vcVoltageFilterCoder); FIELD(ccCurrentFilterCoder); FIELD(ccVoltageFilterCoder);
    FIELD(enableStimulusCoders); FIELD(turnChannelsOnCoders); FIELD(samplingRateCoder); FIELD(clockDividerCoder);
    FIELD(vHoldTunerCoders); FIELD(vHalfTunerCoders); FIELD(cHoldTunerCoders); FIELD(cHalfTunerCoders);
    FIELD(vInitRampTunerCoders); FIELD(vFinalRampTunerCoders); FIELD(tRampTunerCoders); FIELD(quotRampTunerCoders);
    FIELD(remRampTunerCoders); FIELD(activateRampTunerCoders); FIELD(liquidJunctionVoltageCoders);
    FIELD(currentTrackingCoders); FIELD(calibCcCurrentGainCoders); FIELD(calibCcCurrentOffsetCoders);
    FIELD(calibVcVoltageGainCoders); FIELD(calibVcVoltageOffsetCoders); FIELD(calibVcCurrentGainCoders);
    FIELD(calibVcCurrentOffsetCoders); FIELD(calibCcVoltageGainCoders); FIELD(calibCcVoltageOffsetCoders);
    FIELD(calibRShuntConductanceCoders); FIELD(calibRsCorrOffsetDacCoders); FIELD(gateVoltageCoders);
    FIELD(sourceVoltageCoders); FIELD(calSwCoders); FIELD(vcSwCoders); FIELD(ccSwCoders); FIELD(vcCcSelCoders);
    FIELD(ccStimEnCoders); FIELD(sourceForVoltageChannelCoder); FIELD(sourceForCurrentChannelCoder);
    FIELD(numberOfStatesCoder); FIELD(initialStateCoder); FIELD(stateArrayMovingAverageLengthCoder);
    FIELD(enableStateArrayChannelsCoder); FIELD(stateAppliedVoltageCoders); FIELD(stateTimeoutFlagCoders);
    FIELD(stateTriggerFlagCoders); FIELD(stateTriggerDeltaFlagCoders); FIELD(stateTimeoutValueCoders);
    FIELD(stateTimeoutNextStateCoders); FIELD(stateMinTriggerCurrentCoders); FIELD(stateMaxTriggerCurrentCoders);
    FIELD(stateTriggerNextStateCoders); FIELD(zapCoders); FIELD(zapDurationCoder); FIELD(stimRestCoder);
    FIELD(bitDebugCoder); FIELD(wordDebugCoder); FIELD(protocolResetCoder); FIELD(protocolIdCoder);
    FIELD(protocolItemsNumberCoder); FIELD(protocolSweepsNumberCoder); FIELD(voltageProtocolRestCoders);
    FIELD(currentProtocolRestCoders); FIELD(voltageProtocolStim0Coders); FIELD(voltageProtocolStim0StepCoders);
    FIELD(voltageProtocolStim1Coders); FIELD(voltageProtocolStim1StepCoders); FIELD(currentProtocolStim0Coders);
    FIELD(currentProtocolStim0StepCoders); FIELD(currentProtocolStim1Coders); FIELD(currentProtocolStim1StepCoders);
    FIELD(protocolTime0Coders); FIELD(protocolTime0StepCoders); FIELD(protocolFrequency0Coders);
    FIELD(protocolFrequency0StepCoders); FIELD(protocolItemIdxCoders); FIELD(protocolNextItemIdxCoders);
    FIELD(protocolLoopRepetitionsCoders); FIELD(protocolApplyStepsCoders); FIELD(protocolStimHalfCoders);
    FIELD(protocolItemTypeCoders); FIELD(protocolItemDigitalOutCoders); FIELD(liquidJunctionCompensationCoders);
    FIELD(liquidJunctionAutoStopCoders); FIELD(liquidJunctionResetCoders); FIELD(pipetteCapEnCompensationCoders);
    FIELD(pipetteCapValCompensationMultiCoders); FIELD(membraneCapEnCompensationCoders);
    FIELD(membraneCapValCompensationMultiCoders); FIELD(membraneCapTauValCompensationMultiCoders);
    FIELD(rsCorrEnCompensationCoders); FIELD(rsCorrValCompensationCoders); FIELD(rsCorrBwCompensationCoders);
    FIELD(rsPredEnCompensationCoders); FIELD(rsPredGainCompensationCoders); FIELD(rsPredTauCompensationCoders);
    FIELD(pipetteCapCcEnCompensationCoders); FIELD(pipetteCapCcValCompensationMultiCoders);
    FIELD(spiCommandCoder); FIELD(spiDataLoadCoder); FIELD(customFlagsCoders); FIELD(customOptionsCoders);
    FIELD(customDoublesCoders);

    /*! Added after the Phase 0 review: description data that never reaches a coder */
    FIELD(protocolFrequencyRange);
    FIELD(positiveProtocolFrequencyRange);
    FIELD(digitalOutputsNum);
    FIELD(stateMaxNum);
    FIELD(stateWordOffset);
    FIELD(stateWordsNum);
    FIELD(clockDividersNum);
    FIELD(gateVoltageRange);
    FIELD(sourceVoltageRange);
    FIELD(gpRanges);
    FIELD(liquidJunctionRange);
    FIELD(liquidJunctionResolution);
    FIELD(liquidJunctionSameRangeAsVcDac);
    FIELD(subtractLiquidJunctionFromCcFlag);
    FIELD(calibrationFileRequired);
    FIELD(compensationOptionStrings);
    FIELD(customFlagsDefault);
    FIELD(customOptionsDescriptions);
    FIELD(customOptionsDefault);
    FIELD(customDoublesDefault);
    FIELD(minLiquidJunctionEstimationTimeS);
    FIELD(minLiquidJunctionTransientTimeS);
    FIELD(rawDataFilterCutoffFrequency);
    FIELD(rawDataFilterLowPassFlag);
    FIELD(maxDownSamplingRatio);
    FIELD(maxRxRawBytesRead);
    FIELD(upgradeNotes);

    /*! Every coder the constructors created must be one of the named members above, or it is listed here
     *  (with its position in construction order) so nothing escapes the snapshot. */
    put(lines, "coders.size", d.coders.size());
    const std::set <const CommandCoder *> named = namedCoders;
    for (size_t i = 0; i < d.coders.size(); i++) {
        if (named.count(d.coders[i]) == 0) {
            coder(lines, "coders.unnamed[" + std::to_string(i) + "]", d.coders[i]);
        }
    }

    /*! Command words as the constructor leaves them (some devices preset words, e.g. 192 BLM fw_v07 word 9) */
    put(lines, "txStatus.size", d.txStatus->size);
    put(lines, "txStatus.anyChanged", d.txStatus->anyChanged);
    for (int i = 0; i < d.txStatus->size; i++) {
        if (d.txStatus->encodingWords[i] != 0 || d.txStatus->changedWords[i]) {
            lines.push_back("txStatus.word[" + std::to_string(i) + "] = " + std::to_string(d.txStatus->encodingWords[i])
                            + (d.txStatus->changedWords[i] ? " changed" : ""));
        }
    }

    std::string text;
    for (const auto &line : lines) {
        text += line + "\n";
    }
    return text;
}

std::vector <std::string> DeviceInspector::bringUp(MessageDispatcher &d) {
    const auto step = [](const std::string &name, ErrorCodes_t ret) {
        return "bringUp " + name + " -> " + std::to_string(static_cast <long long> (ret));
    };
    std::vector <std::string> lines;
    lines.push_back(step("initializeMemory", d.initializeMemory()));
    d.initializeVariables();
    lines.push_back(step("deviceConfiguration", d.deviceConfiguration()));
    lines.push_back(step("initializeHW", d.initializeHW()));
    return lines;
}

std::vector <std::string> DeviceInspector::drainMessages(MessageDispatcher &d) {
    std::vector <std::string> lines;
    if (d.txMsgBuffer == nullptr) {
        return lines;
    }
    const uint32_t first = (d.txMsgBufferWriteOffset - d.txMsgBufferReadLength) & TX_MSG_BUFFER_MASK;
    for (uint32_t n = 0; n < d.txMsgBufferReadLength; n++) {
        const uint32_t i = (first + n) & TX_MSG_BUFFER_MASK;
        char head[64];
        std::snprintf(head, sizeof(head), "msg trigger %d reset %d words %zu:", static_cast <int> (d.txMsgOption[i].triggerType),
                      static_cast <int> (d.txMsgOption[i].resetControl), d.txMsgToBeSentWords[i].size());
        std::string line = head;
        for (size_t w = 0; w < d.txMsgToBeSentWords[i].size(); w++) {
            char pair[24];
            std::snprintf(pair, sizeof(pair), " %u=%04X", d.txMsgToBeSentWords[i][w], d.txMsgBuffer[i][w]);
            line += pair;
        }
        lines.push_back(line);
    }
    d.txMsgBufferReadLength = 0;
    return lines;
}

std::vector <std::string> DeviceInspector::reconnect(MessageDispatcher &d) {
    std::vector <std::string> lines {"reconnect deinitializeMemory"};
    d.deinitializeMemory();
    const auto again = bringUp(d);
    lines.insert(lines.end(), again.begin(), again.end());
    return lines;
}

size_t DeviceInspector::coderCount(const MessageDispatcher &d) {
    return d.coders.size();
}

void DeviceInspector::feedTemperatures(MessageDispatcher &d, const std::vector <Measurement_t> &temperatures) {
    d.processTemperatureData(temperatures);
}

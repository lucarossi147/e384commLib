/*! \file applydevicedescription.cpp
 *  \brief MessageDispatcher::applyDeviceDescription: maps a devicedb::DeviceDescription onto the members that
 *  the hand-written constructors used to set.
 */
#include "messagedispatcher.h"

#include <set>
#include <stdexcept>

#include "coderfactory.h"
#include "commandcoder.h"
#include "devicedescription.h"

namespace {

using devicedb::CoderTree;
using Trees = std::map <std::string, CoderTree>;

[[noreturn]] void fail(const std::string &what) {
    throw std::runtime_error("device database: " + what);
}

template <typename T>
T *as(CommandCoder *coder, const std::string &role) {
    auto *cast = dynamic_cast <T *> (coder);
    if (cast == nullptr) {
        fail("coder " + role + " has the wrong kind for its member");
    }
    return cast;
}

const CoderTree *take(Trees &trees, const std::string &role, size_t dimensions) {
    const auto it = trees.find(role);
    if (it == trees.end()) {
        return nullptr; /*!< The device has no such coder: the member keeps its default */
    }
    if (it->second.shape.size() != dimensions) {
        fail("coder " + role + " has " + std::to_string(it->second.shape.size()) + " axes, its member needs "
             + std::to_string(dimensions));
    }
    return &it->second;
}

/*! Bind a role to a member of type T*, std::vector <T*> or std::vector <std::vector <T*>>, by shape */
template <typename T>
void bind(Trees &trees, std::set <std::string> &bound, const std::string &role, T *&member) {
    if (const auto *tree = take(trees, role, 0)) {
        member = as <T> (tree->elements.front(), role);
        bound.insert(role);
    }
}

template <typename T>
void bind(Trees &trees, std::set <std::string> &bound, const std::string &role, std::vector <T *> &member) {
    if (const auto *tree = take(trees, role, 1)) {
        member.clear();
        for (auto *coder : tree->elements) {
            member.push_back(as <T> (coder, role));
        }
        bound.insert(role);
    }
}

template <typename T>
void bind(Trees &trees, std::set <std::string> &bound, const std::string &role, std::vector <std::vector <T *> > &member) {
    if (const auto *tree = take(trees, role, 2)) {
        const auto inner = tree->shape[1];
        member.assign(tree->shape[0], {});
        for (size_t i = 0; i < tree->elements.size(); i++) {
            member[i/inner].push_back(as <T> (tree->elements[i], role));
        }
        bound.insert(role);
    }
}

template <typename Map>
Map toUnorderedMap(const std::map <uint16_t, uint16_t> &map) {
    return Map(map.begin(), map.end());
}

}

#define BIND(member) bind(trees, bound, #member, member)

void MessageDispatcher::applyDeviceDescription(const std::string &cppClass) {
    const devicedb::DeviceDescription device = devicedb::load(cppClass);

    /*! Identity and layout */
    deviceName = device.name;
    voltageChannelsNum = device.channels();
    currentChannelsNum = device.channels();
    totalBoardsNum = device.boards;

    /*! Clamping modalities: the stimulus and readout of each one fill the vc/cc members */
    clampingModalitiesArray.clear();
    for (size_t idx = 0; idx < device.clampingConfigurations.size(); idx++) {
        const auto &configuration = device.clampingConfigurations[idx];
        clampingModalitiesArray.push_back(configuration.modality);
        if (configuration.isDefault) {
            defaultClampingModalityIdx = idx;
        }

        const auto &readout = configuration.readout;
        switch (configuration.modality) {
        case VOLTAGE_CLAMP: {
            const auto &stimulus = configuration.stimulus.value();
            vcVoltageRangesArray = stimulus.ranges;
            defaultVcVoltageRangeIdx = stimulus.defaultRange;
            vcVoltageFiltersArray = stimulus.filters;
            defaultVcVoltageFilterIdx = stimulus.defaultFilter;
            vcCurrentRangesArray = readout.ranges;
            defaultVcCurrentRangeIdxs = {readout.defaultRange};
            vcCurrentFiltersArray = readout.filters;
            defaultVcCurrentFilterIdx = readout.defaultFilter;
            sr2LpfVcCurrentMap = toUnorderedMap <decltype(sr2LpfVcCurrentMap)> (readout.adcFilterMap);
            break;
        }

        case CURRENT_CLAMP: {
            const auto &stimulus = configuration.stimulus.value();
            ccCurrentRangesArray = stimulus.ranges;
            defaultCcCurrentRangeIdx = stimulus.defaultRange;
            ccCurrentFiltersArray = stimulus.filters;
            defaultCcCurrentFilterIdx = stimulus.defaultFilter;
            ccVoltageRangesArray = readout.ranges;
            defaultCcVoltageRangeIdx = readout.defaultRange;
            ccVoltageFiltersArray = readout.filters;
            defaultCcVoltageFilterIdx = readout.defaultFilter;
            sr2LpfCcVoltageMap = toUnorderedMap <decltype(sr2LpfCcVoltageMap)> (readout.adcFilterMap);
            break;
        }

        default:
            fail(cppClass + ": clamping modality " + std::to_string(configuration.modality)
                 + " is not mapped onto MessageDispatcher members yet");
        }
    }
    clampingModalitiesNum = clampingModalitiesArray.size();
    vcCurrentRangesNum = vcCurrentRangesArray.size();
    vcVoltageRangesNum = vcVoltageRangesArray.size();
    ccCurrentRangesNum = ccCurrentRangesArray.size();
    ccVoltageRangesNum = ccVoltageRangesArray.size();
    vcCurrentFiltersNum = vcCurrentFiltersArray.size();
    vcVoltageFiltersNum = vcVoltageFiltersArray.size();
    ccCurrentFiltersNum = ccCurrentFiltersArray.size();
    ccVoltageFiltersNum = ccVoltageFiltersArray.size();

    /*! Parameter ranges */
    const auto single = [&] (const std::string &parameter, const std::vector <RangedMeasurement_t> &ranges) {
        if (ranges.size() != 1) {
            fail(cppClass + ": parameter " + parameter + " needs exactly one range");
        }
        return ranges.front();
    };
    for (const auto &[parameter, ranges] : device.parameterRanges) {
        if (parameter == "liquid_junction") {
            liquidJunctionRangesArray = ranges;
            liquidJunctionRangesNum = ranges.size();
        } else if (parameter == "pipette_capacitance") {
            pipetteCapacitanceRange = ranges;
        } else if (parameter == "membrane_capacitance") {
            membraneCapValueRange = ranges;
        } else if (parameter == "membrane_tau") {
            membraneCapTauValueRange = ranges;
        } else if (parameter == "rs_correction") {
            rsCorrValueRange = single(parameter, ranges);
        } else if (parameter == "rs_prediction_gain") {
            rsPredGainRange = single(parameter, ranges);
        } else if (parameter == "rs_prediction_tau") {
            rsPredTauRange = single(parameter, ranges);
        } else if (parameter == "rshunt_conductance") {
            rRShuntConductanceCalibRange = ranges;
        } else if (parameter == "calib_vc_voltage_gain") {
            calibVcVoltageGainRange = single(parameter, ranges);
        } else if (parameter == "calib_cc_current_gain") {
            calibCcCurrentGainRange = single(parameter, ranges);
        } else if (parameter == "calib_vc_current_gain") {
            calibVcCurrentGainRange = single(parameter, ranges);
        } else if (parameter == "calib_cc_voltage_gain") {
            calibCcVoltageGainRange = single(parameter, ranges);
        } else if (parameter == "protocol_time") {
            protocolTimeRange = single(parameter, ranges);
        } else if (parameter == "positive_protocol_time") {
            positiveProtocolTimeRange = single(parameter, ranges);
        } else {
            fail(cppClass + ": parameter " + parameter + " is not mapped onto a MessageDispatcher member yet");
        }
    }

    /*! Sampling */
    samplingRatesNum = device.samplingRates.size();
    defaultSamplingRateIdx = device.defaultSamplingRate;
    realSamplingRatesArray.clear();
    integrationStepArray.clear();
    sr2srm.clear();
    for (uint32_t idx = 0; idx < device.samplingRates.size(); idx++) {
        realSamplingRatesArray.push_back(device.samplingRates[idx].rate);
        integrationStepArray.push_back(device.samplingRates[idx].integrationStep);
        sr2srm[idx] = device.samplingRates[idx].mode;
    }
    if (!device.clockDividers.empty()) {
        clockDividersNum = device.clockDividers.size();
        clockDividersArray = device.clockDividers;
    }

    /*! Coders: every role must land on the member of the same name */
    Trees trees = devicedb::buildCoders(device, coders);
    std::set <std::string> bound;

    BIND(asicResetCoder); BIND(fpgaResetCoder); BIND(overHeatingModeCoder); BIND(clampingModeCoder);
    BIND(vcCurrentRangeCoders); BIND(vcVoltageRangeCoders); BIND(ccCurrentRangeCoders); BIND(ccVoltageRangeCoders);
    BIND(vcCurrentFilterCoder); BIND(vcVoltageFilterCoder); BIND(ccCurrentFilterCoder); BIND(ccVoltageFilterCoder);
    BIND(enableStimulusCoders); BIND(turnChannelsOnCoders); BIND(samplingRateCoder); BIND(clockDividerCoder);
    BIND(vHoldTunerCoders); BIND(vHalfTunerCoders); BIND(cHoldTunerCoders); BIND(cHalfTunerCoders);
    BIND(vInitRampTunerCoders); BIND(vFinalRampTunerCoders); BIND(tRampTunerCoders); BIND(quotRampTunerCoders);
    BIND(remRampTunerCoders); BIND(activateRampTunerCoders); BIND(liquidJunctionVoltageCoders);
    BIND(currentTrackingCoders); BIND(calibCcCurrentGainCoders); BIND(calibCcCurrentOffsetCoders);
    BIND(calibVcVoltageGainCoders); BIND(calibVcVoltageOffsetCoders); BIND(calibVcCurrentGainCoders);
    BIND(calibVcCurrentOffsetCoders); BIND(calibCcVoltageGainCoders); BIND(calibCcVoltageOffsetCoders);
    BIND(calibRShuntConductanceCoders); BIND(calibRsCorrOffsetDacCoders); BIND(gateVoltageCoders);
    BIND(sourceVoltageCoders); BIND(calSwCoders); BIND(vcSwCoders); BIND(ccSwCoders); BIND(vcCcSelCoders);
    BIND(ccStimEnCoders); BIND(sourceForVoltageChannelCoder); BIND(sourceForCurrentChannelCoder);
    BIND(numberOfStatesCoder); BIND(initialStateCoder); BIND(stateArrayMovingAverageLengthCoder);
    BIND(enableStateArrayChannelsCoder); BIND(stateAppliedVoltageCoders); BIND(stateTimeoutFlagCoders);
    BIND(stateTriggerFlagCoders); BIND(stateTriggerDeltaFlagCoders); BIND(stateTimeoutValueCoders);
    BIND(stateTimeoutNextStateCoders); BIND(stateMinTriggerCurrentCoders); BIND(stateMaxTriggerCurrentCoders);
    BIND(stateTriggerNextStateCoders); BIND(zapCoders); BIND(zapDurationCoder); BIND(stimRestCoder);
    BIND(bitDebugCoder); BIND(wordDebugCoder); BIND(protocolResetCoder); BIND(protocolIdCoder);
    BIND(protocolItemsNumberCoder); BIND(protocolSweepsNumberCoder); BIND(voltageProtocolRestCoders);
    BIND(currentProtocolRestCoders); BIND(voltageProtocolStim0Coders); BIND(voltageProtocolStim0StepCoders);
    BIND(voltageProtocolStim1Coders); BIND(voltageProtocolStim1StepCoders); BIND(currentProtocolStim0Coders);
    BIND(currentProtocolStim0StepCoders); BIND(currentProtocolStim1Coders); BIND(currentProtocolStim1StepCoders);
    BIND(protocolTime0Coders); BIND(protocolTime0StepCoders); BIND(protocolFrequency0Coders);
    BIND(protocolFrequency0StepCoders); BIND(protocolItemIdxCoders); BIND(protocolNextItemIdxCoders);
    BIND(protocolLoopRepetitionsCoders); BIND(protocolApplyStepsCoders); BIND(protocolStimHalfCoders);
    BIND(protocolItemTypeCoders); BIND(protocolItemDigitalOutCoders); BIND(liquidJunctionCompensationCoders);
    BIND(liquidJunctionAutoStopCoders); BIND(liquidJunctionResetCoders); BIND(pipetteCapEnCompensationCoders);
    BIND(pipetteCapValCompensationMultiCoders); BIND(membraneCapEnCompensationCoders);
    BIND(membraneCapValCompensationMultiCoders); BIND(membraneCapTauValCompensationMultiCoders);
    BIND(rsCorrEnCompensationCoders); BIND(rsCorrValCompensationCoders); BIND(rsCorrBwCompensationCoders);
    BIND(rsPredEnCompensationCoders); BIND(rsPredGainCompensationCoders); BIND(rsPredTauCompensationCoders);
    BIND(pipetteCapCcEnCompensationCoders); BIND(pipetteCapCcValCompensationMultiCoders);
    BIND(spiCommandCoder); BIND(spiDataLoadCoder); BIND(customFlagsCoders); BIND(customOptionsCoders);
    BIND(customDoublesCoders);

    for (const auto &[role, tree] : trees) {
        if (bound.count(role) == 0) {
            fail(cppClass + ": coder " + role + " has no MessageDispatcher member of that name");
        }
    }
}

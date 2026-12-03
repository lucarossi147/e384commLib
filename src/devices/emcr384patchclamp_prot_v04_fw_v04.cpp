#include "emcr384patchclamp_prot_v04_fw_v04.h"
#include "utils.h"

Emcr384PatchClamp_prot_v04_fw_v04::Emcr384PatchClamp_prot_v04_fw_v04(std::string di) :
    EmcrOpalKellyDevice(di) {

    /*! Name, channels, boards, clamping modalities with their ranges, filters and defaults, sampling rates,
     *  compensation, calibration and protocol ranges, and every coder:
     *  src/devicedb/devices/emcr384patchclamp_prot_v04_fw_v04.sql */
    applyDeviceDescription("Emcr384PatchClamp_prot_v04_fw_v04");

    fwSize_B = 6313296;
    motherboardBootTime_s = fwSize_B/OKY_MOTHERBOARD_FPGA_BYTES_PER_S+5;
    waitingTimeBeforeReadingData = 2; //s

    rxSyncWord = 0x5aa5;

    packetsPerFrame = 1;

    totalChannelsNum = voltageChannelsNum+currentChannelsNum;

    rxWordOffsets[RxMessageDataLoad] = 0;
    rxWordLengths[RxMessageDataLoad] = (voltageChannelsNum+currentChannelsNum)*packetsPerFrame;

    rxWordOffsets[RxMessageDataHeader] = rxWordOffsets[RxMessageDataLoad] + rxWordLengths[RxMessageDataLoad];
    rxWordLengths[RxMessageDataHeader] = 4;

    rxWordOffsets[RxMessageDataTail] = rxWordOffsets[RxMessageDataHeader] + rxWordLengths[RxMessageDataHeader];
    rxWordLengths[RxMessageDataTail] = 1;

    rxWordOffsets[RxMessageStatus] = rxWordOffsets[RxMessageDataTail] + rxWordLengths[RxMessageDataTail];
    rxWordLengths[RxMessageStatus] = 1;

    rxMaxWords = totalChannelsNum*packetsPerFrame; /*! \todo FCON da aggiornare se si aggiunge un pacchetto di ricezione più lungo del pacchetto dati */
    maxInputDataLoadSize = rxMaxWords*RX_WORD_SIZE;

    txDataWords = 4888; /** \todo recheck MPAC, aggiornato il 20231004*///4504; /*! \todo FCON AGGIORNARE MAN MANO CHE SI AGGIUNGONO CAMPI */
    txDataWords = ((txDataWords+1)/2)*2; /*! Since registers are written in blocks of 2 16 bits words, create an even number */
    txMaxWords = txDataWords;
    txMaxRegs = (txMaxWords+1)/2; /*! Ceil of the division by 2 (each register is a 32 bits word) */

    /*! Channel sources */
    availableVoltageSourcesIdxs.VoltageFromVoltageClamp = ChannelSourceVoltageFromVoltageClamp;
    availableVoltageSourcesIdxs.VoltageFromCurrentClamp = ChannelSourceVoltageFromCurrentClamp;
//    availableVoltageSourcesIdxs.VoltageFromDynamicClamp = ChannelSourceVoltageFromDynamicClamp;
//    availableVoltageSourcesIdxs.VoltageFromVoltagePlusDynamicClamp = ChannelSourceVoltageFromVoltagePlusDynamicClamp;

    availableCurrentSourcesIdxs.CurrentFromVoltageClamp = ChannelSourceCurrentFromVoltageClamp;
    availableCurrentSourcesIdxs.CurrentFromCurrentClamp = ChannelSourceCurrentFromCurrentClamp;
//    availableCurrentSourcesIdxs.CurrentFromDynamicClamp = ChannelSourceCurrentFromDynamicClamp;
//    availableCurrentSourcesIdxs.CurrentFromCurrentPlusDynamicClamp = ChannelSourceCurrentFromCurrentPlusDynamicClamp;

    /*! Protocols parameters */
    protocolFpgaClockFrequencyHz = 10.0e3;

    voltageProtocolStepImplemented = true;
    voltageProtocolRampImplemented = true;
    voltageProtocolSinImplemented = false;

    currentProtocolStepImplemented = true;
    currentProtocolRampImplemented = true;
    currentProtocolSinImplemented = false;

    protocolMaxItemsNum = 15;
    protocolWordOffset = 204;
    protocolItemsWordsNum = 16;

    defaultLiquidJunctionRangeIdx = defaultVcVoltageRangeIdx;

    defaultVoltageHoldTuner = {0.0, vcVoltageRangesArray[defaultVcVoltageRangeIdx].prefix, vcVoltageRangesArray[defaultVcVoltageRangeIdx].unit};
    defaultCurrentHoldTuner = {0.0, ccCurrentRangesArray[defaultCcCurrentRangeIdx].prefix, ccCurrentRangesArray[defaultCcCurrentRangeIdx].unit};

    defaultVoltageHalfTuner = {0.0, vcVoltageRangesArray[defaultVcVoltageRangeIdx].prefix, vcVoltageRangesArray[defaultVcVoltageRangeIdx].unit};
    defaultCurrentHalfTuner = {0.0, ccCurrentRangesArray[defaultCcCurrentRangeIdx].prefix, ccCurrentRangesArray[defaultCcCurrentRangeIdx].unit};

    /*! VC Voltage calib offset (DAC)*/
    calibVcVoltageOffsetRanges = vcVoltageRangesArray;

    /*! CC current calib offset (DAC)*/
    calibCcCurrentOffsetRanges = ccCurrentRangesArray;

    /*! VC current calib offset (ADC)*/
    calibVcCurrentOffsetRanges = vcCurrentRangesArray;

    /*! CC voltage calib offset (ADC)*/
    calibCcVoltageOffsetRanges = ccVoltageRangesArray;


    /*! Compensations */
    /*! compValueMatrix contains one vector of compensation values for each of the channels (e.g. 384 channels) */
    compValueMatrix.resize(currentChannelsNum, std::vector <double>(CompensationUserParamsNum));
    selectedRsCorrBws.resize(currentChannelsNum);

    /*! Compensation type enables, one element per channel*/
    compensationsEnableFlags[CompCfast].resize(currentChannelsNum);
    compensationsEnableFlags[CompCslow].resize(currentChannelsNum);
    compensationsEnableFlags[CompRsCorr].resize(currentChannelsNum);
    compensationsEnableFlags[CompRsPred].resize(currentChannelsNum);
    compensationsEnableFlags[CompCcCfast].resize(currentChannelsNum);
    fill(compensationsEnableFlags[CompCfast].begin(), compensationsEnableFlags[CompCfast].end(), false);
    fill(compensationsEnableFlags[CompCslow].begin(), compensationsEnableFlags[CompCslow].end(), false);
    fill(compensationsEnableFlags[CompRsCorr].begin(), compensationsEnableFlags[CompRsCorr].end(), false);
    fill(compensationsEnableFlags[CompRsPred].begin(), compensationsEnableFlags[CompRsPred].end(), false);
    fill(compensationsEnableFlags[CompCcCfast].begin(), compensationsEnableFlags[CompCcCfast].end(), false);

    /*! Injection capacitances of the membrane capacitance ranges, used by computeAsicCmCinj */
    membraneCapValueInjCapacitance = {5.0, 15.0, 45.0, 135.0};

    /*! \todo FCON inizializzare con valori di default per prima attivazione GUI*/
    CompensationControl_t control;
    std::vector <CompensationUserParams_t> availableCompensationsControls = {U_CpVc, U_Cm, U_Rs, U_RsCp, U_RsPg, U_CpCc};
    for (auto param : availableCompensationsControls) {
        compensationControls[param].resize(currentChannelsNum);
        this->getCompensationControl(param, control);
        std::fill(compensationControls[param].begin(), compensationControls[param].end(), control);
    }

    /*! COMPENSATION OPTIONS STRINGS*/
    compensationOptionStrings.resize(CompensationTypesNum);
    compensationOptionStrings[CompRsCorr].resize(CompensationRsCorrBwNum);

    rsCorrBwArray.resize(CompensationRsCorrBwNum);
    rsCorrBwArray[CompensationRsCorrBw39_789kHz].value = 39.789 / this->clockRatio;
    rsCorrBwArray[CompensationRsCorrBw39_789kHz].prefix = UnitPfxKilo;
    rsCorrBwArray[CompensationRsCorrBw39_789kHz].unit = "Hz";
    rsCorrBwArray[CompensationRsCorrBw19_894kHz].value = 19.894 / this->clockRatio;
    rsCorrBwArray[CompensationRsCorrBw19_894kHz].prefix = UnitPfxKilo;
    rsCorrBwArray[CompensationRsCorrBw19_894kHz].unit = "Hz";
    rsCorrBwArray[CompensationRsCorrBw9_947kHz].value = 9.947 / this->clockRatio;
    rsCorrBwArray[CompensationRsCorrBw9_947kHz].prefix = UnitPfxKilo;
    rsCorrBwArray[CompensationRsCorrBw9_947kHz].unit = "Hz";
    rsCorrBwArray[CompensationRsCorrBw4_974kHz].value = 4.974 / this->clockRatio;
    rsCorrBwArray[CompensationRsCorrBw4_974kHz].prefix = UnitPfxKilo;
    rsCorrBwArray[CompensationRsCorrBw4_974kHz].unit = "Hz";
    rsCorrBwArray[CompensationRsCorrBw2_487kHz].value = 2.487 / this->clockRatio;
    rsCorrBwArray[CompensationRsCorrBw2_487kHz].prefix = UnitPfxKilo;
    rsCorrBwArray[CompensationRsCorrBw2_487kHz].unit = "Hz";
    rsCorrBwArray[CompensationRsCorrBw1_243kHz].value = 1.243 / this->clockRatio;
    rsCorrBwArray[CompensationRsCorrBw1_243kHz].prefix = UnitPfxKilo;
    rsCorrBwArray[CompensationRsCorrBw1_243kHz].unit = "Hz";
    rsCorrBwArray[CompensationRsCorrBw0_622kHz].value = 0.622 / this->clockRatio;
    rsCorrBwArray[CompensationRsCorrBw0_622kHz].prefix = UnitPfxKilo;
    rsCorrBwArray[CompensationRsCorrBw0_622kHz].unit = "Hz";
    rsCorrBwArray[CompensationRsCorrBw0_311kHz].value = 0.311 / this->clockRatio;
    rsCorrBwArray[CompensationRsCorrBw0_311kHz].prefix = UnitPfxKilo;
    rsCorrBwArray[CompensationRsCorrBw0_311kHz].unit = "Hz";
    defaultRsCorrBwIdx = CompensationRsCorrBw39_789kHz;

    compensationOptionStrings[CompRsCorr][CompensationRsCorrBw39_789kHz] = rsCorrBwArray[CompensationRsCorrBw39_789kHz].niceLabel();
    compensationOptionStrings[CompRsCorr][CompensationRsCorrBw19_894kHz] = rsCorrBwArray[CompensationRsCorrBw19_894kHz].niceLabel();
    compensationOptionStrings[CompRsCorr][CompensationRsCorrBw9_947kHz] = rsCorrBwArray[CompensationRsCorrBw9_947kHz].niceLabel();
    compensationOptionStrings[CompRsCorr][CompensationRsCorrBw4_974kHz] = rsCorrBwArray[CompensationRsCorrBw4_974kHz].niceLabel();
    compensationOptionStrings[CompRsCorr][CompensationRsCorrBw2_487kHz] = rsCorrBwArray[CompensationRsCorrBw2_487kHz].niceLabel();
    compensationOptionStrings[CompRsCorr][CompensationRsCorrBw1_243kHz] = rsCorrBwArray[CompensationRsCorrBw1_243kHz].niceLabel();
    compensationOptionStrings[CompRsCorr][CompensationRsCorrBw0_622kHz] = rsCorrBwArray[CompensationRsCorrBw0_622kHz].niceLabel();
    compensationOptionStrings[CompRsCorr][CompensationRsCorrBw0_311kHz] = rsCorrBwArray[CompensationRsCorrBw0_311kHz].niceLabel();

    /*! Default values */
    currentRanges.resize(currentChannelsNum);
    std::fill(currentRanges.begin(), currentRanges.end(), vcCurrentRangesArray[defaultVcCurrentRangeIdxs[0]]);
    currentResolutions.resize(currentChannelsNum);
    std::fill(currentResolutions.begin(), currentResolutions.end(), currentRanges[0].step);
    voltageRanges.resize(voltageChannelsNum);
    std::fill(voltageRanges.begin(), voltageRanges.end(), vcVoltageRangesArray[defaultVcVoltageRangeIdx]);
    voltageResolutions.resize(voltageChannelsNum);
    std::fill(voltageResolutions.begin(), voltageResolutions.end(), voltageRanges[0].step);
    samplingRate = realSamplingRatesArray[defaultSamplingRateIdx];
    integrationStep = integrationStepArray[defaultSamplingRateIdx];

    // Default USER DOMAIN compensation parameters
    defaultUserDomainParams.resize(CompensationUserParamsNum);
    defaultUserDomainParams[U_CpVc] = pipetteCapacitanceRange[0].min;
    defaultUserDomainParams[U_Cm] = membraneCapValueRange[0].min;
    defaultUserDomainParams[U_Rs] = membraneCapTauValueRange[0].min/membraneCapValueRange[0].min;
    defaultUserDomainParams[U_RsCp] = 1.0;
    defaultUserDomainParams[U_RsPg] = rsPredGainRange.min;
    defaultUserDomainParams[U_CpCc] = pipetteCapacitanceRange[0].min;

    // Initialization of the USER compensation domain with standard parameters
    for (int i = 0; i < currentChannelsNum; i++) {
        compValueMatrix[i][U_CpVc] =  defaultUserDomainParams[U_CpVc];
        compValueMatrix[i][U_Cm] =  defaultUserDomainParams[U_Cm];
        compValueMatrix[i][U_Rs] =  defaultUserDomainParams[U_Rs];
        compValueMatrix[i][U_RsCp] =  defaultUserDomainParams[U_RsCp];
        compValueMatrix[i][U_RsPg] =  defaultUserDomainParams[U_RsPg];
        compValueMatrix[i][U_CpCc] =  defaultUserDomainParams[U_CpCc];
    }

    // Initialization of the RsCorr bandwidth option with default option
    for (int i = 0; i < currentChannelsNum; i++) {
        selectedRsCorrBws[i] = defaultRsCorrBwIdx;
    }

    // Initialization Compensable in USER domain
    std::vector <double> defaultAsicDomainParams;
    for (int i = 0; i < currentChannelsNum; i++) {
        defaultAsicDomainParams = user2AsicDomainTransform(i, defaultUserDomainParams);
        asic2UserDomainCompensable(i, defaultAsicDomainParams, defaultUserDomainParams);
    }

    /*! Default status */
    txStatus->init(txDataWords);
    txStatus->encodingWords[2] = 0x0070; // fans on by default
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::initializeHW() {
    std::this_thread::sleep_for (std::chrono::seconds(motherboardBootTime_s));

    this->resetFpga(true, true);
    this->resetFpga(false, true);
    std::this_thread::sleep_for (std::chrono::milliseconds(1000));

    this->resetAsic(true, true);
    std::this_thread::sleep_for (std::chrono::milliseconds(100));
    this->resetAsic(false, true);

    return Success;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::getCompOptionsFeatures(CompensationTypes_t type, std::vector <std::string> &compOptionsArray) {
    switch (type) {
    case CompRsCorr:
        if (rsCorrBwArray.size()==0) {
            return ErrorFeatureNotImplemented;
        } else {
            compOptionsArray.resize(CompensationRsCorrBwNum);
            for (uint32_t i = 0; i < CompensationRsCorrBwNum; i++) {
                compOptionsArray[i] = compensationOptionStrings[CompRsCorr][i];
            }
            return Success;
        }

        break;

    default:
        return ErrorFeatureNotImplemented;
    }
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::getCompensationEnables(std::vector <uint16_t> channelIndexes, CompensationTypes_t type, std::vector <bool> &onValues) {
    onValues.resize(channelIndexes.size());
    switch (type) {
    case CompCfast:
        if (pipetteCapEnCompensationCoders.size() == 0) {
            return ErrorFeatureNotImplemented;
        }
        for (int i = 0; i < channelIndexes.size(); i++) {
            onValues[i] = vcCompensationsActivated && compensationsEnableFlags[type][channelIndexes[i]];
        }
        break;

    case CompCslow:
        if (membraneCapEnCompensationCoders.size() == 0 ) {
            return ErrorFeatureNotImplemented;
        }
        for (int i = 0; i < channelIndexes.size(); i++) {
            onValues[i] = vcCompensationsActivated && compensationsEnableFlags[type][channelIndexes[i]];
        }
        break;

    case CompRsCorr:
        if (rsCorrEnCompensationCoders.size() == 0) {
            return ErrorFeatureNotImplemented;
        }
        for (int i = 0; i < channelIndexes.size(); i++) {
            onValues[i] = vcCompensationsActivated && compensationsEnableFlags[type][channelIndexes[i]];
        }
        break;

    case CompRsPred:
        if (rsPredEnCompensationCoders.size() == 0) {
            return ErrorFeatureNotImplemented;
        }
        for (int i = 0; i < channelIndexes.size(); i++) {
            onValues[i] = vcCompensationsActivated && compensationsEnableFlags[type][channelIndexes[i]];
        }
        break;

    case CompCcCfast:
        if (pipetteCapCcEnCompensationCoders.size() == 0) {
            return ErrorFeatureNotImplemented;
        }
        for (int i = 0; i < channelIndexes.size(); i++) {
            onValues[i] =  ccCompensationsActivated && compensationsEnableFlags[type][channelIndexes[i]];
        }
        break;

    default:
        return ErrorFeatureNotImplemented;
    }

    return Success;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::enableCompensation(std::vector <uint16_t> channelIndexes, CompensationTypes_t compTypeToEnable, std::vector <bool> onValues, bool applyFlag) {
    switch (compTypeToEnable) {
    case CompCfast:
        if (pipetteCapEnCompensationCoders.size() == 0) {
            return ErrorFeatureNotImplemented;

        } else if (!vcCompensationsActivated) {
            return ErrorCompensationNotEnabled;
        }

        for (int i = 0; i < channelIndexes.size(); i++) {
            compensationsEnableFlags[compTypeToEnable][channelIndexes[i]] = onValues[i];
            pipetteCapEnCompensationCoders[channelIndexes[i]]->encode(onValues[i], txStatus);
            channelModels[channelIndexes[i]]->setCompensatingCfast(onValues[i]);
        }
        break;

    case CompCslow:
        if (membraneCapEnCompensationCoders.size() == 0 ) {
            return ErrorFeatureNotImplemented;

        } else if (!vcCompensationsActivated) {
            return ErrorCompensationNotEnabled;
        }

        for (int i = 0; i < channelIndexes.size(); i++) {
            compensationsEnableFlags[compTypeToEnable][channelIndexes[i]] = onValues[i];
            membraneCapEnCompensationCoders[channelIndexes[i]]->encode(onValues[i], txStatus);
            channelModels[channelIndexes[i]]->setCompensatingCslowRs(onValues[i]);
        }
        break;

    case CompRsCorr:
        if (rsCorrEnCompensationCoders.size() == 0) {
            return ErrorFeatureNotImplemented;

        } else if (!vcCompensationsActivated) {
            return ErrorCompensationNotEnabled;
        }
        for (int i = 0; i < channelIndexes.size(); i++) {
            compensationsEnableFlags[compTypeToEnable][channelIndexes[i]] = onValues[i];
            rsCorrEnCompensationCoders[channelIndexes[i]]->encode(onValues[i], txStatus);
            channelModels[channelIndexes[i]]->setCompensatingRsCp(onValues[i]);
            this->updateLiquidJunctionVoltage(channelIndexes[i], false);
        }
        break;

    case CompRsPred:
        if (rsPredEnCompensationCoders.size() == 0) {
            return ErrorFeatureNotImplemented;

        }else if (!vcCompensationsActivated) {
            return ErrorCompensationNotEnabled;
        }

        for (int i = 0; i < channelIndexes.size(); i++) {
            compensationsEnableFlags[compTypeToEnable][channelIndexes[i]] = onValues[i];
            rsPredEnCompensationCoders[channelIndexes[i]]->encode(onValues[i], txStatus);
            channelModels[channelIndexes[i]]->setCompensatingRsPg(onValues[i]);
        }
        break;

    case CompCcCfast:
        if (pipetteCapCcEnCompensationCoders.size() == 0) {
            return ErrorFeatureNotImplemented;

        } else if (!ccCompensationsActivated) {
            return ErrorCompensationNotEnabled;
        }
        for (int i = 0; i < channelIndexes.size(); i++) {
            compensationsEnableFlags[compTypeToEnable][channelIndexes[i]] = onValues[i];
            pipetteCapCcEnCompensationCoders[channelIndexes[i]]->encode(onValues[i], txStatus);
            channelModels[channelIndexes[i]]->setCompensatingCcCfast(onValues[i]);
        }
        break;

    default:
        return ErrorFeatureNotImplemented;
    }

    if (applyFlag) {
        this->stackOutgoingMessage(txStatus);
    }
    return Success;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::enableVcCompensations(bool enable, bool applyFlag) {
    vcCompensationsActivated = enable;

    for (int i = 0; i < currentChannelsNum; i++) {
        pipetteCapEnCompensationCoders[i]->encode(vcCompensationsActivated && compensationsEnableFlags[CompCfast][i], txStatus);
        membraneCapEnCompensationCoders[i]->encode(vcCompensationsActivated && compensationsEnableFlags[CompCslow][i], txStatus);
        rsCorrEnCompensationCoders[i]->encode(vcCompensationsActivated && compensationsEnableFlags[CompRsCorr][i], txStatus);
        rsPredEnCompensationCoders[i]->encode(vcCompensationsActivated && compensationsEnableFlags[CompRsPred][i], txStatus);
        this->updateLiquidJunctionVoltage(i, false);
    }

    if (applyFlag) {
        this->stackOutgoingMessage(txStatus);
    }

    return Success;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::enableCcCompensations(bool enable, bool applyFlag) {
    ccCompensationsActivated = enable;

    for (int i = 0; i < currentChannelsNum; i++) {
        pipetteCapCcEnCompensationCoders[i]->encode(ccCompensationsActivated && compensationsEnableFlags[CompCcCfast][i], txStatus);
    }

    if (applyFlag) {
        this->stackOutgoingMessage(txStatus);
    }
    return Success;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::setCompValues(std::vector <uint16_t> channelIndexes, CompensationUserParams_t paramToUpdate, std::vector <double> newParamValues, bool applyFlag) {
    std::string debugString = "";
    // make local copy of the user domain param vectors
    std::vector <std::vector <double> > localCompValueSubMatrix;
    localCompValueSubMatrix.resize(channelIndexes.size());
    for (int chIdx = 0; chIdx < channelIndexes.size(); chIdx++) {
        localCompValueSubMatrix[chIdx] = this->compValueMatrix[channelIndexes[chIdx]];
    }

    // for each user param vector
    for (int chIdx = 0; chIdx < localCompValueSubMatrix.size(); chIdx++) {
        // update value in user domain
        localCompValueSubMatrix[chIdx][paramToUpdate] = newParamValues[chIdx];
        // convert user domain to asic domain
        std::vector <double> asicParams = this->user2AsicDomainTransform(channelIndexes[chIdx], localCompValueSubMatrix[chIdx]);
        double temp;

        // select asicParam to encode based on enum
        /*! \todo FCON recheck: IN CASE THERE'S INTERACTION AMONG ASICPARAMS, THEY COULD BE DESCRIBED IN THE SWITCH-CASE */
        switch (paramToUpdate) {
        case U_CpVc:
            //encode
            temp = pipetteCapValCompensationMultiCoders[channelIndexes[chIdx]]->encode(asicParams[A_Cp], txStatus);
            // update asic domain vector with coder return value
            asicParams[A_Cp] = temp;
            break;

        case U_Cm:
            //encode
            temp = pipetteCapValCompensationMultiCoders[channelIndexes[chIdx]]->encode(asicParams[A_Cp], txStatus);
            // update asic domain vector with coder return value
            asicParams[A_Cp] = temp;

            //encode
            temp = membraneCapValCompensationMultiCoders[channelIndexes[chIdx]]->encode(asicParams[A_Cm], txStatus);
            // update asic domain vector with coder return value
            asicParams[A_Cm] = temp;

            //encode
            temp = membraneCapTauValCompensationMultiCoders[channelIndexes[chIdx]]->encode(asicParams[A_Taum], txStatus);
            // update asic domain vector with coder return value
            asicParams[A_Taum] = temp;
            break;

        case U_Rs:
            //encode
            temp = membraneCapTauValCompensationMultiCoders[channelIndexes[chIdx]]->encode(asicParams[A_Taum], txStatus);
            // update asic domain vector with coder return value
            asicParams[A_Taum] = temp;

            //encode
            temp = rsCorrValCompensationCoders[channelIndexes[chIdx]]->encode(asicParams[A_RsCr], txStatus);
            // update asic domain vector with coder return value
            asicParams[A_RsCr] = temp;
            break;

        case U_RsCp:
            //encode
            temp = rsCorrValCompensationCoders[channelIndexes[chIdx]]->encode(asicParams[A_RsCr], txStatus);
            // update asic domain vector with coder return value
            asicParams[A_RsCr] = temp;
            break;

        case U_RsPg:
            //encode
            temp = rsPredGainCompensationCoders[channelIndexes[chIdx]]->encode(asicParams[A_RsPg], txStatus);
            // update asic domain vector with coder return value
            asicParams[A_RsPg] = temp;

            //encode
            temp = rsPredTauCompensationCoders[channelIndexes[chIdx]]->encode(asicParams[A_RsPtau], txStatus);
            // update asic domain vector with coder return value
            asicParams[A_RsPtau] = temp;
            break;

        case U_CpCc:
            //encode
            temp = pipetteCapCcValCompensationMultiCoders[channelIndexes[chIdx]]->encode(asicParams[A_Cp], txStatus);
            // update asic domain vector with coder return value
            asicParams[A_RsPtau] = temp;
            break;
        }

        // convert to user domain
        double oldUCpVc = localCompValueSubMatrix[chIdx][U_CpVc];
        double oldUCpCc = localCompValueSubMatrix[chIdx][U_CpCc];
        localCompValueSubMatrix[chIdx] = asic2UserDomainTransform(channelIndexes[chIdx], asicParams, oldUCpVc, oldUCpCc);

        /*! \todo call here function to compute the compensable value ranges in the user domain*/
        asic2UserDomainCompensable(channelIndexes[chIdx], asicParams, localCompValueSubMatrix[chIdx]);

        //copy back to compValuematrix
        this->compValueMatrix[channelIndexes[chIdx]] = localCompValueSubMatrix[chIdx];

    //end for
    }
    // stack outgoing message
    if (applyFlag) {
        this->stackOutgoingMessage(txStatus);
    }
    return Success;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::setCompOptions(std::vector <uint16_t> channelIndexes, CompensationTypes_t type, std::vector <uint16_t> options, bool applyFlag) {
    switch (type) {
    case CompRsCorr:
        if (rsCorrBwCompensationCoders.empty()) {
            return ErrorFeatureNotImplemented;
        }
        else {
            for (uint32_t i = 0; i < channelIndexes.size(); i++) {
                selectedRsCorrBws[channelIndexes[i]] = options[i];
                rsCorrBwCompensationCoders[channelIndexes[i]]->encode(options[i], txStatus);
            }

            if (applyFlag) {
                this->stackOutgoingMessage(txStatus);
            }
            return Success;
        }
        break;
    }
    return ErrorFeatureNotImplemented;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::turnVoltageReaderOn(bool onValueIn, bool applyFlag) {
    std::vector <bool> trues(currentChannelsNum);
    std::vector <bool> falses(currentChannelsNum);
    std::vector <ClampingModality_t> clamps(currentChannelsNum);

    std::fill(trues.begin(), trues.end(), true);
    std::fill(falses.begin(), falses.end(), false);
    std::fill(clamps.begin(), clamps.end(), ClampingModality_t::CURRENT_CLAMP);

    if (onValueIn) {
        this->turnCcSwOn(allChannelIndexes, trues, false);
        this->setAdcCore(allChannelIndexes, clamps, false);
        this->updateCalibCcVoltageGain(allChannelIndexes, false);
        this->updateCalibCcVoltageOffset(allChannelIndexes, applyFlag);
        this->setAdcFilter();

    } else {
        this->turnCcSwOn(allChannelIndexes, falses, applyFlag);
    }

    return Success;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::turnCurrentReaderOn(bool onValueIn, bool applyFlag) {
    std::vector <bool> trues(currentChannelsNum);
    std::vector <bool> falses(currentChannelsNum);
    std::vector <ClampingModality_t> clamps(currentChannelsNum);

    std::fill(trues.begin(), trues.end(), true);
    std::fill(falses.begin(), falses.end(), false);
    std::fill(clamps.begin(), clamps.end(), ClampingModality_t::VOLTAGE_CLAMP);

    if (onValueIn) {
        this->turnVcSwOn(allChannelIndexes, trues, false);
        this->setAdcCore(allChannelIndexes, clamps, false);
        this->updateCalibVcCurrentGain(allChannelIndexes, false);
        this->updateCalibVcCurrentOffset(allChannelIndexes, applyFlag);
        this->setAdcFilter();

    } else {
        this->turnVcSwOn(allChannelIndexes, falses, applyFlag);
    }

    return Success;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::turnVoltageStimulusOn(bool onValue, bool applyFlag) {
    if (onValue) {
        this->updateCalibVcVoltageGain(allChannelIndexes, false);
        this->updateCalibVcVoltageOffset(allChannelIndexes, applyFlag);

    } else {

    }
    return Success;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::turnCurrentStimulusOn(bool onValue, bool applyFlag) {
    std::vector <bool> trues(currentChannelsNum);
    std::vector <bool> falses(currentChannelsNum);

    std::fill(trues.begin(), trues.end(), true);
    std::fill(falses.begin(), falses.end(), false);

    if (onValue) {
        this->enableCcStimulus(allChannelIndexes, trues, false);
        this->updateCalibCcCurrentGain(allChannelIndexes, false);
        this->updateCalibCcCurrentOffset(allChannelIndexes, applyFlag);

    } else {
        this->enableCcStimulus(allChannelIndexes, falses, applyFlag);
    }

    return Success;
}

std::vector <double> Emcr384PatchClamp_prot_v04_fw_v04::user2AsicDomainTransform(int chIdx, std::vector <double> userDomainParams) {
    std::vector <double> asicDomainParameter;
    asicDomainParameter.resize(CompensationAsicParamsNum);
    double cp; // pipette capacitance
    double cm; // membrane capacitance
    double taum; // membrane capacitance tau
    double rsCr; // Rseries Correction
    double rsPg; //Rseries prediction gain
    double rsPtau; // Resies prediction tau

    double asicCmCinj;

    // membrane capacitance domain conversion
    cm = userDomainParams[U_Cm];

    // pipette capacitance VC to pipette capacitance domain conversion
    /*! \todo aggiungere check se il multicoder esiste sulla size del vettore di puntatori  a multiCoder*/

    MultiCoder::CoderConfig_t aaa;
    membraneCapValCompensationMultiCoders[chIdx]->getConfig(aaa);
    asicCmCinj = computeAsicCmCinj(userDomainParams[U_Cm], vcCompensationsActivated && compensationsEnableFlags[CompCslow][chIdx], aaa);

    if (selectedClampingModality == VOLTAGE_CLAMP) {
        cp = userDomainParams[U_CpVc] + asicCmCinj;
    } else {
        // A_Cp
        cp = userDomainParams[U_CpCc];
    }

    // Series resistance to Membrane tau domain conversion
    taum = userDomainParams[U_Cm] * userDomainParams[U_Rs];

    // Series correction percentage to Series correction resistance domain conversion
    rsCr = userDomainParams[U_Rs] * userDomainParams[U_RsCp] * 0.01; // RsCp is a percentage

    // Series prediction gain domain conversion
    rsPg = userDomainParams[U_RsPg];

    // pipette capacitance CC to Series prediction tau domain conversion
    rsPtau = taum / (userDomainParams[U_RsPg] + 1);

    asicDomainParameter[A_Cp] = cp;
    asicDomainParameter[A_Cm] = cm;
    asicDomainParameter[A_Taum] = taum;
    asicDomainParameter[A_RsCr] = rsCr;
    asicDomainParameter[A_RsPg] = rsPg;
    asicDomainParameter[A_RsPtau] = rsPtau;

    return asicDomainParameter;
}

std::vector <double> Emcr384PatchClamp_prot_v04_fw_v04::asic2UserDomainTransform(int chIdx, std::vector <double> asicDomainParams, double oldUCpVc, double oldUCpCc) {
    std::vector <double> userDomainParameter;
    userDomainParameter.resize(CompensationUserParamsNum);

    double cpVc;
    double cm;
    double rs;
    double rsCp;
    double rsPg;
    double cpCC;

    double asicCmCinj;

    MultiCoder::CoderConfig_t aaa;
    membraneCapValCompensationMultiCoders[chIdx]->getConfig(aaa);
    asicCmCinj = computeAsicCmCinj(asicDomainParams[A_Cm], vcCompensationsActivated && compensationsEnableFlags[CompCslow][chIdx], aaa);

    //  pipette capacitance to pipette capacitance VC domain conversion
    if (selectedClampingModality == VOLTAGE_CLAMP) {
        cpVc = asicDomainParams[A_Cp] - asicCmCinj;
    } else {
        cpVc = oldUCpVc;
    }

    // membrane capacitance domain conversion
    cm = asicDomainParams[A_Cm];

    // membrane tau to Series resistance domain conversion
    rs = asicDomainParams[A_Taum] / asicDomainParams[A_Cm];

    // Series correction resistance to Series correction percentage domain conversion
    rsCp = asicDomainParams[A_RsCr] / rs * 100.0;

    // Series prediction gain domain conversion
    rsPg = -1 + asicDomainParams[A_Taum] / asicDomainParams[A_RsPtau];

    // Series prediction tau to Pipette capacitance CC domain conversion
    if (selectedClampingModality == VOLTAGE_CLAMP) {
        cpCC = oldUCpCc; /*! \todo recheck */
    } else {
        cpCC = asicDomainParams[A_Cp];
    }

    userDomainParameter[U_CpVc] = cpVc;
    userDomainParameter[U_Cm] = cm;
    userDomainParameter[U_Rs] = rs;
    userDomainParameter[U_RsCp] = rsCp;
    userDomainParameter[U_RsPg] = rsPg;
    userDomainParameter[U_CpCc] = cpCC;
    return userDomainParameter;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::asic2UserDomainCompensable(int chIdx, std::vector <double> asicDomainParams, std::vector <double> userDomainParams) {
    /*! \todo still to understand how to obtain them. COuld they be imputs of the function?*/
    std::vector <double> potentialMaxs;
    std::vector <double> potentialMins;

    double myInfinity = std::numeric_limits<double>::infinity();

    double asicCmCinj;
    MultiCoder::CoderConfig_t aaa;
    membraneCapValCompensationMultiCoders[chIdx]->getConfig(aaa);
    asicCmCinj = computeAsicCmCinj(asicDomainParams[A_Cm], vcCompensationsActivated && compensationsEnableFlags[CompCslow][chIdx], aaa);

    /*! Compensable for U_CpVc*/
    compensationControls[U_CpVc][chIdx].maxCompensable = pipetteCapacitanceRange.back().max - asicCmCinj;

    potentialMins.push_back(pipetteCapacitanceRange.front().min - asicCmCinj);
    potentialMins.push_back(0.0);
    compensationControls[U_CpVc][chIdx].minCompensable = *max_element(potentialMins.begin(), potentialMins.end());
    potentialMins.clear();

    compensationControls[U_CpVc][chIdx].step = pipetteCapacitanceRange.front().step;

    /*! Compensable for U_Cm*/
    // max
    /*! MPAC: added +1 after discussion with MBEN and FCON*/
    potentialMaxs.push_back(membraneCapValueRange.back().max);

    potentialMaxs.push_back(membraneCapTauValueRange.back().max/userDomainParams[U_Rs]);

    if (vcCompensationsActivated && compensationsEnableFlags[CompCfast][chIdx]) {
        double zzz1;
        double zzz2;
        for (int i = 0; i < membraneCapValueInjCapacitance.size(); i++) {
            zzz1 = membraneCapValueInjCapacitance[i] + userDomainParams[U_CpVc];
            if (zzz1 <= pipetteCapacitanceRange.back().max) {
                zzz2 = zzz1;
            }
        }
        potentialMaxs.push_back(zzz2);
    } else {
        potentialMaxs.push_back(myInfinity);
    }

    if (vcCompensationsActivated && compensationsEnableFlags[CompRsPred][chIdx]) {
        potentialMaxs.push_back(rsPredTauRange.max*(userDomainParams[U_RsPg]+1)/userDomainParams[U_Rs]);
    } else {
        potentialMaxs.push_back(myInfinity);
    }

    compensationControls[U_Cm][chIdx].maxCompensable = *min_element(potentialMaxs.begin(), potentialMaxs.end());
    potentialMaxs.clear();

    //min
    potentialMins.push_back(membraneCapValueRange.front().min);

    potentialMins.push_back(membraneCapTauValueRange.front().min/userDomainParams[U_Rs]);

    if (vcCompensationsActivated && compensationsEnableFlags[CompRsPred][chIdx]) {
        potentialMins.push_back(rsPredTauRange.min*(userDomainParams[U_RsPg]+1)/userDomainParams[U_Rs]);
    } else {
        potentialMins.push_back(0.0);
    }

    compensationControls[U_Cm][chIdx].minCompensable = *max_element(potentialMins.begin(), potentialMins.end());
    potentialMins.clear();

    //step
    compensationControls[U_Cm][chIdx].step = membraneCapValueRange.front().step;

    /*! Compensable for U_Rs*/
    //max
    if (vcCompensationsActivated && compensationsEnableFlags[CompCslow][chIdx]) {
        potentialMaxs.push_back(membraneCapTauValueRange.back().max/userDomainParams[U_Cm]);
    } else {
        potentialMaxs.push_back(membraneCapTauValueRange.back().max/compensationControls[U_Cm][chIdx].minCompensable);
    }

    if (vcCompensationsActivated && compensationsEnableFlags[CompRsCorr][chIdx]) {
        potentialMaxs.push_back(rsCorrValueRange.max / userDomainParams[U_RsCp] * 100.0);
    } else {
        potentialMaxs.push_back(myInfinity);
    }

    if (vcCompensationsActivated && compensationsEnableFlags[CompRsPred][chIdx]) {
        potentialMaxs.push_back(rsPredTauRange.max * (userDomainParams[U_RsPg]+1) / userDomainParams[U_Cm]);
    } else {
        potentialMaxs.push_back(myInfinity);
    }

    compensationControls[U_Rs][chIdx].maxCompensable = *min_element(potentialMaxs.begin(), potentialMaxs.end());
    potentialMaxs.clear();

    //min
    if (vcCompensationsActivated && compensationsEnableFlags[CompCslow][chIdx]) {
        potentialMins.push_back(membraneCapTauValueRange.front().min / userDomainParams[U_Cm]);
    } else {
        potentialMins.push_back(membraneCapTauValueRange.front().min / compensationControls[U_Cm][chIdx].maxCompensable);
    }

    if (vcCompensationsActivated && compensationsEnableFlags[CompRsCorr][chIdx]) {
        potentialMins.push_back(rsCorrValueRange.min / userDomainParams[U_RsCp] * 100.0);
    } else {
        potentialMins.push_back(0);
    }

    if (vcCompensationsActivated && compensationsEnableFlags[CompRsPred][chIdx]) {
        potentialMins.push_back(rsPredTauRange.min * (userDomainParams[U_RsPg]+1) / userDomainParams[U_Cm]);
    } else {
        potentialMins.push_back(0);
    }

    compensationControls[U_Rs][chIdx].minCompensable = *max_element(potentialMins.begin(), potentialMins.end());
    potentialMins.clear();

    //step
    compensationControls[U_Rs][chIdx].step = 0.1; //MOhm

    /*! Compensable for U_RsCp*/
    // max
    /*! \todo Pay attention to possible divisions by 0*/
    potentialMaxs.push_back(rsCorrValueRange.max / userDomainParams[U_Rs] * 100.0);
    potentialMaxs.push_back(100.0); //%
    compensationControls[U_RsCp][chIdx].maxCompensable = *min_element(potentialMaxs.begin(), potentialMaxs.end());
    potentialMaxs.clear();

    //min
    /*! \todo Pay attention to possible divisions by 0*/
    potentialMins.push_back(0.0); //%
//    potentialMins.push_back(rsCorrValueRange.min / userDomainParams[U_Rs] * 100.0);
    compensationControls[U_RsCp][chIdx].minCompensable = *max_element(potentialMins.begin(), potentialMins.end());
    potentialMins.clear();

    compensationControls[U_RsCp][chIdx].step = 1.0; //%

    /*! Compensable for U_RsPg*/
    //max
    potentialMaxs.push_back(rsPredGainRange.max);
    potentialMaxs.push_back(-1 + userDomainParams[U_Cm] * userDomainParams[U_Rs] / rsPredTauRange.min);
    compensationControls[U_RsPg][chIdx].maxCompensable = *min_element(potentialMaxs.begin(), potentialMaxs.end());
    potentialMaxs.clear();

    //min
    potentialMins.push_back(rsPredGainRange.min);
    potentialMins.push_back(-1 + userDomainParams[U_Cm] * userDomainParams[U_Rs] / rsPredTauRange.max);
    compensationControls[U_RsPg][chIdx].minCompensable = *max_element(potentialMins.begin(), potentialMins.end());
    potentialMins.clear();

    compensationControls[U_RsPg][chIdx].step = rsPredGainRange.step;

    /*! Compensable for U_CpCc*/
    compensationControls[U_CpCc][chIdx].maxCompensable = pipetteCapacitanceRange.back().max;
    compensationControls[U_CpCc][chIdx].minCompensable = pipetteCapacitanceRange.front().min;
    compensationControls[U_CpCc][chIdx].step = pipetteCapacitanceRange.front().step;

    return Success;
}

double Emcr384PatchClamp_prot_v04_fw_v04::computeAsicCmCinj(double cm, bool chanCslowEnable, MultiCoder::CoderConfig_t multiconfigCslow) {
    bool done = false;
    int i;
    double asicCmCinj;
    if ((selectedClampingModality == CURRENT_CLAMP) || ((selectedClampingModality == VOLTAGE_CLAMP) && !chanCslowEnable)) {
        asicCmCinj = 0;
    } else {
        for (i = 0; i<multiconfigCslow.thresholdVector.size(); i++) {
            /*! \todo RECHECK: just <threshold as thresholds are as the mean between the upper bound (Cmax) of this range and the lower bound (Cmin) of the next range */
            if (cm < multiconfigCslow.thresholdVector[i] && !done) {
                asicCmCinj = membraneCapValueInjCapacitance[i];
                done = true;
            }
        }
        if (!done) {
            asicCmCinj = membraneCapValueInjCapacitance[i];
            done = true;
        }
    }
    return asicCmCinj;
}

ErrorCodes_t Emcr384PatchClamp_prot_v04_fw_v04::getCompensationControl(CompensationUserParams_t param, CompensationControl_t &control) {
    switch (param) {
    case U_CpVc:
        control.implemented = true;
        control.min = pipetteCapacitanceRange.front().min;
        control.max = pipetteCapacitanceRange.back().max;
        control.minCompensable = pipetteCapacitanceRange.front().min;
        control.maxCompensable = pipetteCapacitanceRange.back().max;
        control.step = pipetteCapacitanceRange.front().step;
        control.steps = round(1.0+(control.max-control.min)/control.step);
        control.decimals = pipetteCapacitanceRange.front().decimals();
        control.value = pipetteCapacitanceRange.front().min;
        control.prefix = pipetteCapacitanceRange.front().prefix;
        control.unit = pipetteCapacitanceRange.front().unit;
        control.name = "Pipette Capacitance (VC)";
        return Success;

    case U_CpCc:
        control.implemented = true;
        control.min = pipetteCapacitanceRange.front().min;
        control.max = pipetteCapacitanceRange.back().max;
        control.minCompensable = pipetteCapacitanceRange.front().min;
        control.maxCompensable = pipetteCapacitanceRange.back().max;
        control.step = pipetteCapacitanceRange.front().step;
        control.steps = round(1.0+(control.max-control.min)/control.step);
        control.decimals = pipetteCapacitanceRange.front().decimals();
        control.value = pipetteCapacitanceRange.front().min;
        control.prefix = pipetteCapacitanceRange.front().prefix;
        control.unit = pipetteCapacitanceRange.front().unit;
        control.name = "Pipette Capacitance (CC)";
        return Success;

    case U_Cm:
        control.implemented = true;
        control.min = membraneCapValueRange.front().min;
        control.max = membraneCapValueRange.back().max;
        control.minCompensable = membraneCapValueRange.front().min;
        control.maxCompensable = membraneCapValueRange.back().max;
        control.step = membraneCapValueRange.front().step;
        control.steps = round(1.0+(control.max-control.min)/control.step);
        control.decimals = membraneCapValueRange.front().decimals();
        control.value = membraneCapValueRange.front().min;
        control.prefix = membraneCapValueRange.front().prefix;
        control.unit = membraneCapValueRange.front().unit;
        control.name = "Membrane Capacitance";
        return Success;

    case U_Rs:
        control.implemented = true;
        control.min = rsCorrValueRange.min;
        control.max = rsCorrValueRange.max;
        control.minCompensable = rsCorrValueRange.min;
        control.maxCompensable = rsCorrValueRange.max;
        control.step = rsCorrValueRange.step;
        control.steps = rsCorrValueRange.steps();
        control.decimals = rsCorrValueRange.decimals();
        control.value = rsCorrValueRange.min;
        control.prefix = rsCorrValueRange.prefix;
        control.unit = rsCorrValueRange.unit;
        control.name = "Access Resistance";
        return Success;

    case U_RsCp:
        control.implemented = true;
        control.min = 1.0;
        control.max = 100.0;
        control.minCompensable = 1.0;
        control.maxCompensable = 100.0;
        control.step = 1.0;
        control.steps = round(1.0+(control.max-control.min)/control.step);
        control.decimals = 1;
        control.value = 1.0;
        control.prefix = UnitPfxNone;
        control.unit = "%";
        control.name = "Correction Percentage";
        return Success;

    case U_RsPg:
        control.implemented = true;
        control.min = rsPredGainRange.min;
        control.max = rsPredGainRange.max;
        control.minCompensable = rsPredGainRange.min;
        control.maxCompensable = rsPredGainRange.max;
        control.step = rsPredGainRange.step;
        control.steps = rsPredGainRange.steps();
        control.decimals = rsPredGainRange.decimals();
        control.value = rsPredGainRange.min;
        control.prefix = rsPredGainRange.prefix;
        control.unit = rsPredGainRange.unit;
        control.name = "Prediction Gain";
        return Success;

    default:
        return ErrorFeatureNotImplemented;
    }
}

#ifndef MESSAGEDISPATCHER_H
#define MESSAGEDISPATCHER_H

#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif

#include <string>
#include <memory>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <cmath>

#include "e384commlib_errorcodes.h"
#include "e384commlib_global.h"
#include "boardmodel.h"

#ifdef E384COMMLIB_LABVIEW_WRAPPER
#include "e384commlib_global_addendum.h"
#endif

#define SHORT_OFFSET_BINARY (static_cast <double> (0x8000))
#define SHORT_MAX (static_cast <double> (0x7FFF))
#define SHORT_MIN (-SHORT_MAX-1.0)
#define USHORT_MAX (static_cast <double> (0xFFFF))
#define UINT10_MAX (static_cast <double> (0x3FF))
#define UINT13_MAX (static_cast <double> (0x1FFF))
#define INT13_MAX (static_cast <double> (0x0FFF))
#define INT14_MAX (static_cast <double> (0x1FFF))
#define UINT14_MAX (static_cast <double> (0x3FFF))
#define INT18_MAX (static_cast <double> (0x1FFFF))
#define INT24_MAX (static_cast <double> (0x7FFFFF))
#define INT24_MIN (-INT24_MAX-1.0)
#define UINT24_MAX (static_cast <double> (0xFFFFFF))
#define UINT28_MAX (static_cast <double> (0xFFFFFFF))
#define INT28_MAX (static_cast <double> (0x7FFFFFF))
#define INT28_MIN (-INT28_MAX-1.0)
#define LUINT32_MAX (static_cast <double> (0xFFFFFFFF))
#define LINT32_MAX (static_cast <double> (0x7FFFFFFF))
#define LINT32_MIN (-LINT32_MAX-1.0)
#define UINT48_MAX (static_cast <double> (0xFFFFFFFFFFFF))

//#define USE_2ND_ORDER_BUTTERWORTH

#ifdef USE_2ND_ORDER_BUTTERWORTH
#define IIR_ORD 2
#define IIR_2_SIN_PI_4 (2.0*sin(M_PI/4.0))
#define IIR_2_COS_PI_4 (2.0*cos(M_PI/4.0))
#define IIR_2_COS_PI_4_2 (IIR_2_COS_PI_4*IIR_2_COS_PI_4)
#define FILTER_CLIP_NEEDED
#else /*! 1st order iir */
#define IIR_ORD 1
#endif

#define RX_WORD_SIZE (sizeof(uint16_t)) // 16 bit word
#define RX_32WORD_SIZE (sizeof(uint32_t)) // 16 bit word
#define RX_FEW_PACKETS_COEFF 0.01 /*!< = 10.0/1000.0: 10.0 because I want to get data once every 10ms, 1000 to convert sampling rate from Hz to kHz */
#define RX_MAX_BYTES_TO_WAIT_FOR 16384

#define TX_WORD_SIZE (sizeof(uint16_t)) // 16 bit word
#define TX_MSG_BUFFER_SIZE 0x10000 /*!< Number of messages. Always use a power of 2 for efficient circular buffer management through index masking */
#define TX_MSG_BUFFER_MASK (TX_MSG_BUFFER_SIZE-1)
#define TX_MAX_WRITE_TRIES 10

class CommandCoder;
class BoolCoder;
class BoolArrayCoder;
class DoubleCoder;
class MultiCoder;
class FrameManager;
struct CommandStatus;
struct RxMessage;

#ifndef E384COMMLIB_LABVIEW_WRAPPER
using namespace e384CommLib;
#endif

class E384COMMLIBSHARED_EXPORT MessageDispatcher {
    friend class DeviceInspector; /*!< Test-only read access to the device state (tests/deviceinspector.h) */

    friend class FrameManager;

public:
    typedef struct FwUpgradeInfo { /*! Defaults to "no upgrades available" */
        bool available = false;
        unsigned char fwVersion = 0xFF;
        std::string fwName = "";
    } FwUpgradeInfo_t;

    /*****************\
     *  Ctor / Dtor  *
    \*****************/

    /*! \brief Constructor.
     *  \note Don't call directly, the connectDevice should be used to get a MessageDispatcher.
     *
     * \param deviceId [in] Serial number of the device.
     */
    MessageDispatcher(std::string deviceId);

    /*! \brief Destructor.
     */
    virtual ~MessageDispatcher();

    typedef enum RxMessageTypes {
        RxMessageDataLoad,
        RxMessageVoltageThenCurrentDataLoad,
        RxMessageCurrentDataLoad,
        RxMessageCurrentBlocksDataLoad,
        RxMessageVoltageDataLoad,
        RxMessageVoltageAndGpDataLoad,
        RxMessageDataHeader,
        RxMessageDataTail,
        RxMessageStatus,
        RxMessageTemperature,
        RxMessageOnTime,
        RxMessageSyncStatus,
        RxMessageDoubleSyncStatus,
        RxMessageSpiDataLoad,
        RxMessageCalEeepromDataLoad,
        RxMessageDebugData,
        RxMessageNum
    } RxMessageTypes_t;

    typedef enum CompensationTypes {
        CompCfast,      // pipette voltage clamp
        CompCslow,      // membrane
        CompRsComp,     // rseries compensation
        CompRsCorr,     // rseries correction
        CompRsPred,     // rseries prediction
        CompGLeak,      // leakage conductance
        VCCompensationsNum,
        CompCcCfast = VCCompensationsNum,    // pipette current clamp
        CompBridgeRes,  // bridge balance
        CompensationTypesNum
    } CompensationTypes_t;

    typedef enum CompensationUserParams {
        U_CpVc,     // VCPipetteCapacitance
        U_Cm,       // MembraneCapacitance
        U_Rs,       // SeriesResistance
        U_RsCp,     // SeriesCorrectionPerc
        U_RsCl,     // SeriesCorrectionLag
        U_RsPg,     // SeriesPredictionGain
        U_RsPp,     // SeriesPredictionPerc
        U_RsPt,     // SeriesPredictionTau
        U_LkG,      // LeakConductance
        U_CpCc,     // CCPipetteCapacitance
        U_BrB,      // CCBridgeBalance
        CompensationUserParamsNum
    } CompensationUserParams_t;

    /************************\
     *  Connection methods  *
    \************************/

    /*! \brief Detects devices the library can connect to.
     *  \note the device must be recognizable and not already owned.
     *
     * \param deviceIds [out] List devices IDs.
     * \return Error code.
     */
    static ErrorCodes_t detectDevices(std::vector <std::string> &deviceIds);

    /*! \brief Checks whether the FTDI libraries are available when an FTDI device is plugged in.
     *  \note The FTDI libraries (FTD2XX, libMPSSE) are loaded at runtime, only when an FTDI device is used.
     *  If they are missing, FTDI devices are not listed by detectDevices: use this method to tell the user why.
     *
     * \param details [out] Description of the last library loading error (empty if none).
     * \return ErrorFtdiDriverNotFound if an FTDI device is plugged in and FTD2XX cannot be loaded, Success otherwise.
     */
    static ErrorCodes_t getFtdiDriverStatus(std::string &details);

    /*! \brief Checks whether e384_cyusb.dll is available when a UDB device is plugged in.
     *  \note e384_cyusb.dll (the only binary containing the Cypress CyAPI library) is loaded at runtime,
     *  only when a UDB device is used. If it is missing, UDB devices are not listed by detectDevices:
     *  use this method to tell the user why.
     *
     * \param details [out] Description of the last library loading error (empty if none).
     * \return ErrorCyUsbDriverNotFound if a UDB device is plugged in and e384_cyusb.dll cannot be loaded, Success otherwise.
     */
    static ErrorCodes_t getCyUsbDriverStatus(std::string &details);

    /*! \brief Checks whether okFrontPanel.dll is available when an Opal Kelly device is plugged in.
     *  \note okFrontPanel.dll (Opal Kelly FrontPanel) is delay-loaded, only when an Opal Kelly device is used.
     *  If it is missing, Opal Kelly devices are not listed by detectDevices: use this method to tell the user why.
     *
     * \param details [out] Description of the last library loading error (empty if none).
     * \return ErrorOkDriverNotFound if an Opal Kelly device is plugged in and okFrontPanel.dll cannot be loaded, Success otherwise.
     */
    static ErrorCodes_t getOkDriverStatus(std::string &details);

    /*! \brief Lists all plugged in devices.
     *
     * \param deviceIds [out] List of plugged in devices IDs.
     * \return Error code.
     */
    static ErrorCodes_t listAllDevices(std::vector <std::string> &deviceIds);

    /*! \brief Get information about plugged in device.
     *  \note Do not use this method if you already connected to the device via the connectDevice method
     *
     * \param deviceId [in] Serial number of the device.
     * \param deviceVersion [out] Version of the device (device family). -1 if not available.
     * \param deviceSubVersion [out] Subversion of the device (increases with PCB changes). -1 if not available.
     * \param fwMajor [out] Major version of the firmware (increases with device's firmware major releases, i.e. lost retrocompatibility, need of a new SW class). -1 if not available.
     * \param fwMajor [out] Minor version of the firmware (increases with device's firmware minor releases, i.e. retrocompatibility, new feature which does not require a new SW class). -1 if not available.
     * \param fwPatch [out] Patch version of the firmware (increases with device's firmware patch releases, i.e. retrocompatibility, bug fix which does not require a new SW class). -1 if not available.
     * \return Error code.
     */
    static ErrorCodes_t getDeviceInfo(std::string deviceId, unsigned int &deviceVersion, unsigned int &deviceSubVersion, unsigned int &fwMajor, unsigned int &fwMinor, unsigned int &fwPatch);

    /*! \brief Connects to a specific device.
     * Calling this method if a device is already connected will return an error code.
     *
     * \param deviceId [in] Device ID of the device to connect to.
     * \param messageDispatcher [out] Class to control the device.
     * \return Error code.
     */
    static ErrorCodes_t connectDevice(std::string deviceId, MessageDispatcher * &messageDispatcher);

    /*! \brief Indicates if there's a firmware upgrade for the selected device.
     *
     * \param deviceId [in] Device ID of the device to check for upgrades.
     * \return Success if the device is upgradable.
     */
    static ErrorCodes_t isDeviceUpgradable(std::string deviceId);

    /*! \brief Upgrades the device's firmware.
     *  \note The commlib can upgrade the device only if it finds the firmware on the file system in the FW folder.
     *
     * \param deviceId [in] Device ID of the device to be upgraded.
     * \return Error code.
     */
    static ErrorCodes_t upgradeDevice(std::string deviceId);

    /*! \brief Initialize the device.
     *  \note Internal method used by the commlib during the connection. Must not be called.
     *
     * \param fwPath [in] Path to the firmware file (if needed).
     * \return Error code.
     */
    ErrorCodes_t initialize(std::string fwPath);

    /*! \brief Deinitialize the device.
     *  \note Internal method used by the commlib during the disconnection. Must not be called.
     *
     * \return Error code.
     */
    void deinitialize();

    /*! \brief Disconnects from connected device.
     * \param overheatFlag [in] false: standard disconnection; true: enable, (if available) overheating conuntermeasures (e.g. turn off power supplies).
     * Calling this method if no device is connected will return an error code.
     *
     * \return Error code.
     */
    virtual ErrorCodes_t disconnectDevice(bool overheatFlag = false);

    /*! \brief Enables or disables message types, so that disabled messages are not returned by getNextMessage.
     *  \note The last message of a specific type not queued becaused it's disabled with this method can be retrieved via the method getStoredMessage.
     *  \note Message types are available in e384commlib_global.h.
     *
     * \param messageType [in] Message type to enable or disable.
     * \param flag [in] true to enable the message type, false to disable it.
     * \return Error code.
     */
    virtual ErrorCodes_t enableRxMessageType(MsgTypeId_t messageType, bool flag);

    /***************************************\
     *  Channels overview support methods  *
    \***************************************/

    /*! \brief Command used by EMCR to get the channel models for the board selected in the channels overview.
     *
     * \param boardIdx [in] board index.
     * \param channels [out] models of the channels in the selected board.
     * \return Error code.
     */
    ErrorCodes_t getChannelsOnBoard(uint16_t boardIdx, std::vector <ChannelModel *> &channels);

    /*! \brief Command used by EMCR to get the channel models for the row selected in the channels overview.
     *
     * \param rowIdx [in] row index.
     * \param channels [out] models of the channels in the selected row.
     * \return Error code.
     */
    ErrorCodes_t getChannelsOnRow(uint16_t rowIdx, std::vector <ChannelModel *> &channels);

    /*! \brief Command used by EMCR to get the name of the connected device.
     *
     * \return The name as a std::string.
     */
    std::string getDeviceName();

    /*! \brief Get the serial number of the connected device.
     *
     * \return The S/N as a std::string.
     */
    std::string getDeviceSerial();

    /*! \brief Get information about a connected device.
     *
     * \param deviceVersion [out] Version of the device (device family). -1 if not available.
     * \param deviceSubVersion [out] Subversion of the device (increases with PCB changes). -1 if not available.
     * \param fwMajor [out] Major version of the firmware (increases with device's firmware major releases, i.e. lost retrocompatibility, need of a new SW class). -1 if not available.
     * \param fwMajor [out] Minor version of the firmware (increases with device's firmware minor releases, i.e. retrocompatibility, new feature which does not require a new SW class). -1 if not available.
     * \param fwPatch [out] Patch version of the firmware (increases with device's firmware patch releases, i.e. retrocompatibility, bug fix which does not require a new SW class). -1 if not available.
     * \return Error code.
     */
    virtual ErrorCodes_t getDeviceInfo(unsigned int &deviceVersion, unsigned int &deviceSubVersion, unsigned int &fwMajor, unsigned int &fwMinor, unsigned int &fwPatch) = 0;

    /****************\
     *  Tx methods  *
    \****************/

    /*! \brief Forces the commands to be sent to the device.
     *
     * \return Error code.
     */
    virtual ErrorCodes_t sendCommands();

    /*! \brief Start the protocol defined with the setVoltageProtocolStructure or setCurrentProtocolStructure method.
     *
     * \return Error code.
     */
    virtual ErrorCodes_t startProtocol();

    /*! \brief Stops the currently applied protocol.
     *
     * \return Error code.
     */
    virtual ErrorCodes_t stopProtocol();

    /*! \brief Start the state array (if available).
     *
     * \return Error code.
     */
    virtual ErrorCodes_t startStateArray();

    /*! \brief Start a zap pulse.
     *
     * \param channelIndexes [in] Channels to be zapped.
     * \param duration [in] Duration of the zap pulse.
     * \return Error code.
     */
    virtual ErrorCodes_t zap(std::vector <uint16_t> channelIndexes, Measurement_t duration);

    /*! \brief Reset the device's ASIC.
     *  \note This should be used if the readout seems unreliable, e.g. heady drifts, increased noise, saturation, etc.
     *
     * \param reset [in] False sets the ASIC in normal operation state, true sets in reset state.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t resetAsic(bool resetFlag, bool applyFlag = true);

    /*! \brief Reset the device's FPGA.
     *  \note This should be used if the device seems unresponsive.
     *
     * \param reset [in] False sets the FPGA in normal operation state, true sets in reset state.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t resetFpga(bool resetFlag, bool applyFlag = true);

    /*! \brief Set the holding voltage tuner. This value is added to the whole voltage protocol currently applied and to the following.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param voltages [in] Vector of voltage offsets.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setVoltageHoldTuner(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> voltages, bool applyFlag);

    /*! \brief Set the holding current tuner. This value is added to the whole current protocol currently applied and to the following.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param currents [in] Vector of current offsets.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCurrentHoldTuner(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> currents, bool applyFlag);

    /*! \brief Set the ramp voltage tuner. This ramp is added to the whole voltage protocol currently applied and to the following.
     * \note The ramps start immediately when this command is issued.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param initialVoltages [in] Vector of ramp initial voltage.
     * \param finalVoltages [in] Vector of ramp final voltage.
     * \param durations [in] Vector of ramp duration.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setVoltageRampTuner(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> initialVoltages, std::vector <Measurement_t> finalVoltages, std::vector <Measurement_t> durations, bool applyFlag = true);

    /*! \brief Set the channel voltage half. This value is added to the voltage protocol items that have the vHalfFlag set.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param voltages [in] Vector of voltage halfs.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setVoltageHalf(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> voltages, bool applyFlag);

    /*! \brief Set the channel current half. This value is added to the current protocol items that have the cHalfFlag set.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param currents [in] Vector of current halfs.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCurrentHalf(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> currents, bool applyFlag);


    /*! \brief Set the voltage reference for the device.
     *
     * \param voltage [in] Voltage (in mV) for the reference.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setVoltageReference(Measurement_t voltage, bool applyFlag);

    /*! \brief Activate or deactivate the automatic subtraction of the liquid junction compensated in VC from the CC readout.
     *
     * \param flag [in] true: the liquid junction potential is subtracted from the CC readout; false: the CC readout is unaffected.
     * \return Error code.
     */
    ErrorCodes_t subtractLiquidJunctionFromCc(bool flag);

    /*! \brief Set the current offset to the default value.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    ErrorCodes_t resetOffsetRecalibration(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set the liquid junction voltage. Contrarily to the voltage hold tuner, this voltage contribute is not reflected in the voltage readout
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param voltages [in] Vector of voltage offsets.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setLiquidJunctionVoltage(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> voltages, bool applyFlag);

    /*! \brief Set the liquid junction voltage to 0.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t resetLiquidJunctionVoltage(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set the gate voltage on a specific board.
     *
     * \param boardIndexes [in] Vector of Indexes for the boards to control.
     * \param gateVoltages [in] Vector of gate voltages.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setGateVoltages(std::vector <uint16_t> boardIndexes, std::vector <Measurement_t> gateVoltages, bool applyFlag);

    /*! \brief Set the source voltage on a specific board.
     *
     * \param boardIndexes [in] Vector of Indexes for the boards to control.
     * \param sourceVoltages [in] Vector of gate voltages.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setSourceVoltages(std::vector <uint16_t> boardIndexes, std::vector <Measurement_t> sourceVoltages, bool applyFlag);

    /*! \brief Set the values for all the calibration parameters.
     *
     * \param calibParams [in] Structure containing all the calibration parameters required by the device.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibParams(CalibrationParams_t calibParams);

    /*! \brief Set a VC current gain on a specific channel.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param gains [in] Vector of current gains.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibVcCurrentGain(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> gains, bool applyFlag);

    /*! \brief Update the VC current gain on a specific channel.
     *  \note Method used internally to set the correct calibration value after a range change.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t updateCalibVcCurrentGain(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set a VC current offset on a specific channel.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param offsets [in] Vector of current offsets.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibVcCurrentOffset(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> offsets, bool applyFlag);

    /*! \brief Update the VC current offset on a specific channel.
     *  \note Method used internally to set the correct calibration value after a range change.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t updateCalibVcCurrentOffset(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set a VC Voltage gain on a specific channel.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param gains [in] Vector of current gains.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibCcVoltageGain(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> gains, bool applyFlag);

    /*! \brief Update the VC Voltage gain on a specific channel.
     *  \note Method used internally to set the correct calibration value after a range change.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t updateCalibCcVoltageGain(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set a VC voltage offset on a specific channel.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param offsets [in] Vector of current offsets.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibCcVoltageOffset(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> offsets, bool applyFlag);

    /*! \brief Update the VC voltage offset on a specific channel.
     *  \note Method used internally to set the correct calibration value after a range change.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t updateCalibCcVoltageOffset(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set a CC voltage gain on a specific channel.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param gains [in] Vector of voltage gains.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibVcVoltageGain(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> gains, bool applyFlag);

    /*! \brief Update the CC voltage gain on a specific channel.
     *  \note Method used internally to set the correct calibration value after a range change.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t updateCalibVcVoltageGain(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set a CC voltage offset on a specific channel.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param offsets [in] Vector of voltage offsets.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibVcVoltageOffset(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> offsets, bool applyFlag);

    /*! \brief Update the CC voltage offset on a specific channel.
     *  \note Method used internally to set the correct calibration value after a range change.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t updateCalibVcVoltageOffset(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set a CC current gain on a specific channel.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param gains [in] Vector of voltage gains.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibCcCurrentGain(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> gains, bool applyFlag);

    /*! \brief Update the CC current gain on a specific channel.
     *  \note Method used internally to set the correct calibration value after a range change.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t updateCalibCcCurrentGain(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set a CC current offset on a specific channel.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param offsets [in] Vector of voltage offsets.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibCcCurrentOffset(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> offsets, bool applyFlag);

    /*! \brief Update the CC current offset on a specific channel.
     *  \note Method used internally to set the correct calibration value after a range change.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t updateCalibCcCurrentOffset(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set a Rs correction offset on a specific channel.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param offsets [in] Vector of voltage offsets.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibRsCorrOffsetDac(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> offsets, bool applyFlag);

    /*! \brief Update the Rs correction offset on a specific channel.
     *  \note Method used internally to set the correct calibration value after a range change.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t updateCalibRsCorrOffsetDac(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set a shunt resistance correction on a specific channel.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to control.
     * \param offsets [in] Vector of shunt resistances.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibRShuntConductance(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> conductances, bool applyFlag);

    /*! \brief Update the shunt resistance correction on a specific channel.
     *  \note Method used internally to set the correct calibration value after a range change.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t updateCalibRShuntConductance(std::vector <uint16_t> channelIndexes, bool applyFlag);

    /*! \brief Set the current range for voltage clamp for all channels.
     * \note set range for all channels for devices which can set different ranges to different channels.
     *
     * \param currentRangeIdx [in] Index of the current range to be set.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setVCCurrentRange(uint16_t currentRangeIdx, bool applyFlag);

    /*! \brief Set the current range for voltage clamp for the selected channels.
     * \note usable only for devices which can set different ranges to different channels.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param currentRangeIdx [in] Vector of indexes of the current range to be set.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setVCCurrentRange(std::vector <uint16_t> channelIndexes, std::vector <uint16_t> currentRangeIdx, bool applyFlag);

    /*! \brief Set the voltage range for voltage clamp.
     *
     * \param voltageRangeIdx [in] Index of the voltage range to be set.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setVCVoltageRange(uint16_t voltageRangeIdx, bool applyFlag);

    /*! \brief Set the current range for current clamp.
     *
     * \param currentRangeIdx [in] Index of the current range to be set.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCCCurrentRange(uint16_t currentRangeIdx, bool applyFlag);

    /*! \brief Set the voltage range for current clamp for all channels.
     * \note set range for all channels for devices which can set different ranges to different channels.
     *
     * \param voltageRangeIdx [in] Index of the voltage range to be set.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCCVoltageRange(uint16_t voltageRangeIdx, bool applyFlag);

    /*! \brief Set the voltage range for current clamp for all channels.
     * \note usable only for devices which can set different ranges to different channels.
     *
     * \param channelIndexes [in] Vector of Indexes for the channels to update.
     * \param voltageRangeIdx [in] Vector of indexes of the voltage range to be set.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCCVoltageRange(std::vector <uint16_t> channelIndexes, std::vector <uint16_t> voltageRangeIdx, bool applyFlag);

    /*! \brief Set the voltage range for liquid junction correction voltage clamp.
     *
     * \param idx [in] Index of the voltage range to be set.
     * \return Error code.
     */
    virtual ErrorCodes_t setLiquidJunctionRange(uint16_t idx);

    /*! \brief Sets the low pass filter on the voltage stimulus.
     *
     * \param filterIdx [in] Index of the desired filtering option.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setVoltageStimulusLpf(uint16_t filterIdx, bool applyFlag);

    /*! \brief Sets the low pass filter on the current stimulus.
     *
     * \param filterIdx [in] Index of the desired filtering option.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCurrentStimulusLpf(uint16_t filterIdx, bool applyFlag);

    /*! \brief Enable or disable the stimulus on a specific channel.
     *
     * \param channelIndexes [in] Vector of indexes of the channel to control.
     * \param onValues [in] Vector of on values: True to turn the stimulus on, false to turn it off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t enableStimulus(std::vector <uint16_t> channelIndexes, std::vector <bool> onValues, bool applyFlag);

    /*! \brief Turns on and off a specific channel.
     *
     * \param channelIndexes [in] Vector of indexes of the channel to control.
     * \param onValues [in] Vector of on values: True to turn the channel on (close the IN SWITCH), false to turn it off (open the SWITCH).
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t turnChannelsOn(std::vector <uint16_t> channelIndexes, std::vector <bool> onValues, bool applyFlag);

    /*! \brief Open and closes the calibration switch for a specific channel.
     *
     * \param channelIndexes [in] Vector of indexes of the channel to control.
     * \param onValues [in] Vector of on values: True to close the channel calibration switch, false to open it.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t turnCalSwOn(std::vector <uint16_t> channelIndexes, std::vector <bool> onValues, bool applyFlag);

    /*! \brief Check if the device has calibration switches.
     *
     * \return Success if calibration switches are available.
     */
    virtual ErrorCodes_t hasCalSw();

    /*! \brief Open and closes the voltage clamp switch for a specific channel.
     *  \note Method used internally during clamping modalities changes.
     *
     * \param channelIndexes [in] Vector of indexes of the channel to control.
     * \param onValues [in] Vector of on values: True to close the channel voltage clamp switch, false to open it.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t turnVcSwOn(std::vector <uint16_t> channelIndexes, std::vector <bool> onValues, bool applyFlag);

    /*! \brief Open and closes the current clamp switch for a specific channel.
     *  \note Method used internally during clamping modalities changes.
     *
     * \param channelIndexes [in] Vector of indexes of the channel to control.
     * \param onValues [in] Vector of on values: True to close the channel current clamp switch, false to open it.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t turnCcSwOn(std::vector <uint16_t> channelIndexes, std::vector <bool> onValues, bool applyFlag);

    /*! \brief Set the ADC multiplexer for a specific channel.
     *  \note Method used internally during clamping modalities changes.
     *
     * \param channelIndexes [in] Vector of indexes of the channel to control.
     * \param onValues [in] Vector of on values: True to use the data from the voltage clamp, false to use the data from the current clamp.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setAdcCore(std::vector <uint16_t> channelIndexes, std::vector <ClampingModality_t> clampingModes, bool applyFlag);

    /*! \brief Enables or disables the stimulus in current clamp.
     *  \note The stimulus is disabled via a physical switch, not by digital means, so this allows the I0 current clamp mode
     *
     * \param channelIndexes [in] Vector of indexes of the channel to control.
     * \param onValues [in] Vector of on values: True to enable the stimulus, false to disable it.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t enableCcStimulus(std::vector <uint16_t> channelIndexes, std::vector <bool> onValues, bool applyFlag);

    /*! \brief Select the clamping modality.
     *  \note Method used internally. Used the overloaded method which takes ClampingModality_t as argument.
     *
     * \param idx [in] Index of the clamping modality to select.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \param stopProtocolFlag [in] true, to automatically stop the currently applied stimulation before changing modality.
     * \return Error code.
     */
    virtual ErrorCodes_t setClampingModality(uint32_t idx, bool applyFlag, bool stopProtocolFlag);

    /*! \brief Select the clamping modality.
     *
     * \param mode [in] Index of the clamping modality to select.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \param stopProtocolFlag [in] true, to automatically stop the currently applied stimulation before changing modality.
     * \return Error code.
     */
    ErrorCodes_t setClampingModality(ClampingModality_t mode, bool applyFlag, bool stopProtocolFlag = true);

    /*! \brief Set the data sources for voltage channels.
     *
     * \param source [in] Index of the data source to be set for voltage channels.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setSourceForVoltageChannel(uint16_t source, bool applyFlag);

    /*! \brief Set the data sources for current channels.
     *
     * \param source [in] Index of the data source to be set for current channels.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setSourceForCurrentChannel(uint16_t source, bool applyFlag);

    /*! \brief Execute the readout offset recalibration.
     * \note The readout offset recalibration needs to be run in open circuit in voltage clamp and in short circuit in current clamp.
     * This way the readout is guaranteed to be zero and the recalibration can be performed.
     *
     * \param channelIndexes [in] Channel indexes.
     * \param onValues [in] Array of booleans, one for each channel: True to turn the recalibration on, false to turn it off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t readoutOffsetRecalibration(std::vector <uint16_t> channelIndexes, std::vector <bool> onValues, bool applyFlag);

    /*! \brief Execute liquid junction compensation.
     * \note The liquid junction compensation tunes the offset of the applied voltage so that the acquired current is 0.
     * \note Do not use in open circuit: if there's a current offset in open circuit use the readoutOffsetRecalibration to fix it.
     * \note This is a recalibartion procedure of the voltage offset, so the value is not added to the returned current trace.
     *
     * \param channelIndexes [in] Channel indexes.
     * \param onValues [in] Array of booleans, one for each channel: True to turn the compensation algorithm on, false to turn it off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t liquidJunctionCompensation(std::vector <uint16_t> channelIndexes, std::vector <bool> onValues, bool applyFlag);

    /*! \brief Execute liquid junction compensation.
     * \note The liquid junction compensation tunes the offset of the applied voltage so that the acquired current is 0.
     * \note Do not use in open circuit: if there's a current offset in open circuit use the readoutOffsetRecalibration to fix it.
     * \note This is a recalibartion procedure of the voltage offset, so the value is not added to the returned current trace.
     * \deprecated Use liquidJunctionCompensation instead.
     *
     * \param channelIndexes [in] Channel indexes.
     * \param onValues [in] Array of booleans, one for each channel: True to turn the compensation algorithm on, false to turn it off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t digitalOffsetCompensation(std::vector <uint16_t> channelIndexes, std::vector <bool> onValues, bool applyFlag);

    /*! \brief Set currents to be kept by tuning the voltage.
     * \param channelIndexes [in] Channel indexes.
     * \param currents [in] Array of desired currents.
     * \param enable [in] true: takes control of the voltage to get the desired current; false: stops the current tracking algorithm.
     * \return Error code.
     */
    virtual ErrorCodes_t setCurrentTracking(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> currents, bool enable);

    /*! \brief Update the ADC filter based on the current range and sampling rate configuration.
     *  \note Method used internally to automatically correct the filtering during range or sampling rate changes.
     *
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setAdcFilter(bool applyFlag = false);

    /*! \brief Set the sampling rate.
     *
     * \param samplingRateIdx [in] Index of the sampling rate to be set.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setSamplingRate(uint16_t samplingRateIdx, bool applyFlag);

    /*! \brief Set the ASIC's clock divider.
     *
     * \param clockDivIdx [in] Index of the clock divider to be set.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setClockDiv(uint16_t clockDivIdx, bool applyFlag);

    /*! \brief Set the downsampling ratio, so that the final sampling rate is the value selected by the setSamplingRate method, divided by the downsampling ratio.
     *  \note In order to avoid aliasing, any downsampling ratio other than 1 will automatically activate a low pass filter with cut off frequency SR/4,
     *  were SR is the final sampling rate, after decimation.
     *
     * \param ratio [in] Decimation ratio.
     * \return Error code.
     */
    ErrorCodes_t setDownsamplingRatio(uint32_t ratio);

    /*! \brief Set the raw data filter cut off frequency and type.
     *  \note If a downsampling ratio other than 1 is set, the raw data filter is always active, it is always of type low pass, and only cutoff frequencies lower than
     *  SR/4 are accepted.
     *
     * \param cutoffFrequency [in] Cut off frequency of the raw data filter.
     * \param lowPassFlag [in] true: set a low pass filter; false: set a high pass filter.
     * \param activeFlag [in] true: enable the filter; false: disable the filter.
     * \return Error code.
     */
    ErrorCodes_t setRawDataFilter(Measurement_t cutoffFrequency, bool lowPassFlag, bool activeFlag);

    /*! \brief Turn on/off the voltage reader for each channel.
     *  \note The voltage is read by the current clamp ADC.
     *  \note In some devices the ADC can't be turned on independently of the DAC.
     *  \note This only activates the circuitry: in order to have the device return the desired channels use #setSourceForVoltageChannel.
     *
     * \param onValue [in] True to turn the voltage reader on, false to turn it off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t turnVoltageReaderOn(bool onValueIn, bool applyFlag);

    /*! \brief Turn on/off the current reader for each channel.
     *  \note The current is read by the current clamp ADC.
     *  \note In some devices the ADC can't be turned on independently of the DAC.
     *  \note This only activates the circuitry: in order to have the device return the desired channels use #setSourceForCurrentChannel.
     *
     * \param onValue [in] True to turn the current reader on, false to turn it off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t turnCurrentReaderOn(bool onValueIn, bool applyFlag);

    /*! \brief Turn on/off the voltage stimulus for each channel.
     *
     * \param onValue [in] True to turn the voltage stimulus on, false to turn it off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t turnVoltageStimulusOn(bool onValue, bool applyFlag);

    /*! \brief Turn on/off the current stimulus for each channel.
     *
     * \param onValue [in] True to turn the current stimulus on, false to turn it off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t turnCurrentStimulusOn(bool onValue, bool applyFlag);

    /*! \brief Describes the structure of an incoming voltage protocol.
     *
     * \param protId [in] Protocol identifier number.
     * \param itemsNum [in] Number of protocol items.
     * \param sweepsNum [in] Number of sweeps of the protocol.
     * \param vRest [in] Voltage that will be applied when the protocol ends.
     * \param stopProtocolFlag [in] true, to automatically stop the currently applied stimulation before applying the new one.
     * \note Each sweep increases the stepped parameters by 1 step.
     * \return Error code.
     */
    virtual ErrorCodes_t setVoltageProtocolStructure(uint16_t protId, uint16_t itemsNum, uint16_t sweepsNum, Measurement_t vRest, bool stopProtocolFlag = true);

    /*! \brief Commits a voltage protocol item consisting of a constant voltage.
     *  Steps can be defined for both voltage and duration to make them change at any iteration.
     *  Loops can also be defined to repeat a given sequence of items more than once,
     *  e.g. sequence 0123232345 can be reduced to 012345 where item 3 has \p nextItem set to 2 and
     *  repsNum set to 3
     *
     * \param itemIdx [in] Index of the current protocol item.
     * \param nextItemIdx [in] Index of the protocol item that will follow, i.e. used as a goto to create loops.
     * \param loopReps [in] Number of loop repetitions before moving on.
     * \param applyStepsFlag [in] 0x0: each repetition is a replica; 0x1 each repetition increases stepped parameters by 1 step.
     * \param v0 [in] Initial voltage.
     * \param v0Step [in] Voltage step.
     * \param t0 [in] Initial duration.
     * \param t0Step [in] Duration step.
     * \param vHalfFlag [in] 0x0: do not add vHalfFlag to this item; 0x1 add vHalfFlag to this item.
     * \param activeDigitalOutputs [in] Vector (could be empty) of the indexes of the digital outputs that must be logically high during the item execution.
     * \note Items that do not end a loop must have \p nextItemIdx = \<actual item\> + 1 and \p loopReps = 1.
     * \return Error code.
     */
    virtual ErrorCodes_t setVoltageProtocolStep(uint16_t itemIdx, uint16_t nextItemIdx, uint16_t loopReps, bool applyStepsFlag, Measurement_t v0, Measurement_t v0Step, Measurement_t t0, Measurement_t t0Step, bool vHalfFlag, std::vector <uint16_t> activeDigitalOutputs = {});

    /*! \brief Commits a voltage protocol item consisting of a voltage ramp.
     *  Loops can also be defined to repeat a given sequence of items more than once,
     *  e.g. sequence 0123232345 can be reduced to 012345 where item 3 has \p nextItem set to 2 and
     *  repsNum set to 3
     *
     * \param itemIdx [in] Index of the current protocol item.
     * \param nextItemIdx [in] Index of the protocol item that will follow, i.e. used as a goto to create loops.
     * \param loopReps [in] Number of loop repetitions before moving on.
     * \param applyStepsFlag [in] 0x0: each repetition is a replica; 0x1 each repetition increases stepped parameters by 1 step.
     * \param v0 [in] Initial voltage.
     * \param v0Step [in] Voltage step.
     * \param vFinal [in] Final voltage.
     * \param vFinalStep [in] Voltage step.
     * \param t0 [in] Duration.
     * \param t0Step [in] Duration step.
     * \param vHalfFlag [in] 0x0: do not add vHalfFlag to this item; 0x1 add vHalfFlag to this item.
     * \param activeDigitalOutputs [in] Vector (could be empty) of the indexes of the digital outputs that must be logically high during the item execution.
     * \note Items that do not end a loop must have \p nextItemIdx = \<actual item\> + 1 and \p loopReps = 1.
     * \return Error code.
     */
    virtual ErrorCodes_t setVoltageProtocolRamp(uint16_t itemIdx, uint16_t nextItemIdx, uint16_t loopReps, bool applyStepsFlag, Measurement_t v0, Measurement_t v0Step, Measurement_t vFinal, Measurement_t vFinalStep, Measurement_t t0, Measurement_t t0Step, bool vHalfFlag, std::vector <uint16_t> activeDigitalOutputs = {});

    /*! \brief Commits a voltage protocol item consisting of a sinusoidal wave.
     *  Loops can also be defined to repeat a given sequence of items more than once,
     *  e.g. sequence 0123232345 can be reduced to 012345 where item 3 has \p nextItem set to 2 and
     *  repsNum set to 3
     *
     * \param itemIdx [in] Index of the current protocol item.
     * \param nextItemIdx [in] Index of the protocol item that will follow, i.e. used as a goto to create loops.
     * \param loopReps [in] Number of loop repetitions before moving on.
     * \param applyStepsFlag [in] 0x0: each repetition is a replica; 0x1 each repetition increases stepped parameters by 1 step.
     * \param v0 [in] Voltage offset.
     * \param v0Step [in] Voltage step.
     * \param vAmp [in] Voltage amplitude.
     * \param vAmpStep [in] Voltage amplitude step.
     * \param f0 [in] Oscillation frequency.
     * \param f0Step [in] Oscillation frequency step.
     * \param vHalfFlag [in] 0x0: do not add vHalfFlag to this item; 0x1 add vHalfFlag to this item.
     * \param activeDigitalOutputs [in] Vector (could be empty) of the indexes of the digital outputs that must be logically high during the item execution.
     * \note Items that do not end a loop must have \p nextItemIdx = \<actual item\> + 1 and \p loopReps = 1.
     * \return Error code.
     */
    virtual ErrorCodes_t setVoltageProtocolSin(uint16_t itemIdx, uint16_t nextItemIdx, uint16_t loopReps, bool applyStepsFlag, Measurement_t v0, Measurement_t v0Step, Measurement_t vAmp, Measurement_t vAmpStep, Measurement_t f0, Measurement_t f0Step, bool vHalfFlag, std::vector <uint16_t> activeDigitalOutputs = {});

    /*! \brief Describes the structure of an incoming current protocol.
     *
     * \param protId [in] Protocol identifier number.
     * \param itemsNum [in] Number of protocol items.
     * \param sweepsNum [in] Number of sweeps of the protocol.
     * \param iRest [in] Current that will be applied when the protocol ends.
     * \param stopProtocolFlag [in] true, to automatically stop the currently applied stimulation before applying the new one.
     * \note Each sweep increases the stepped parameter by 1 step.
     * \return Error code.
     */
    virtual ErrorCodes_t setCurrentProtocolStructure(uint16_t protId, uint16_t itemsNum, uint16_t sweepsNum, Measurement_t iRest, bool stopProtocolFlag);

    /*! \brief Commits a current protocol item consisting of a constant current.
     *  Steps can be defined for both current and duration to make them change at any iteration.
     *  Loops can also be defined to repeat a given sequence of items more than once,
     *  e.g. sequence 0123232345 can be reduced to 012345 where item 3 has \p nextItem set to 2 and
     *  repsNum set to 3
     *
     * \param itemIdx [in] Index of the current protocol item.
     * \param nextItemIdx [in] Index of the protocol item that will follow, i.e. used as a goto to create loops.
     * \param loopReps [in] Number of loop repetitions before moving on.
     * \param applyStepsFlag [in] 0x0: each repetition is a replica; 0x1 each repetition increases stepped parameters by 1 step.
     * \param i0 [in] Initial current.
     * \param i0Step [in] Current step.
     * \param t0 [in] Initial duration.
     * \param t0Step [in] Duration step.
     * \param vHalfFlag [in] 0x0: do not add vHalfFlag to this item; 0x1 add vHalfFlag to this item.
     * \param activeDigitalOutputs [in] Vector (could be empty) of the indexes of the digital outputs that must be logically high during the item execution.
     * \note Items that do not end a loop must have \p nextItemIdx = \<actual item\> + 1 and \p loopReps = 1.
     * \return Error code.
     */
    virtual ErrorCodes_t setCurrentProtocolStep(uint16_t itemIdx, uint16_t nextItemIdx, uint16_t loopReps, bool applyStepsFlag, Measurement_t i0, Measurement_t i0Step, Measurement_t t0, Measurement_t t0Step, bool cHalfFlag, std::vector <uint16_t> activeDigitalOutputs = {});

    /*! \brief Commits a current protocol item consisting of a current ramp.
     *  Loops can also be defined to repeat a given sequence of items more than once,
     *  e.g. sequence 0123232345 can be reduced to 012345 where item 3 has \p nextItem set to 2 and
     *  repsNum set to 3
     *
     * \param itemIdx [in] Index of the current protocol item.
     * \param nextItemIdx [in] Index of the protocol item that will follow, i.e. used as a goto to create loops.
     * \param loopReps [in] Number of loop repetitions before moving on.
     * \param applyStepsFlag [in] 0x0: each repetition is a replica; 0x1 each repetition increases stepped parameters by 1 step.
     * \param i0 [in] Initial current.
     * \param i0Step [in] Current step.
     * \param iFinal [in] Final current.
     * \param iFinalStep [in] Current step.
     * \param t0 [in] Duration.
     * \param t0Step [in] Duration step.
     * \param vHalfFlag [in] 0x0: do not add vHalfFlag to this item; 0x1 add vHalfFlag to this item.
     * \param activeDigitalOutputs [in] Vector (could be empty) of the indexes of the digital outputs that must be logically high during the item execution.
     * \note Items that do not end a loop must have \p nextItemIdx = \<actual item\> + 1 and \p loopReps = 1.
     * \return Error code.
     */
    virtual ErrorCodes_t setCurrentProtocolRamp(uint16_t itemIdx, uint16_t nextItemIdx, uint16_t loopReps, bool applyStepsFlag, Measurement_t i0, Measurement_t i0Step, Measurement_t iFinal, Measurement_t iFinalStep, Measurement_t t0, Measurement_t t0Step, bool cHalfFlag, std::vector <uint16_t> activeDigitalOutputs = {});

    /*! \brief Commits a current protocol item consisting of a sinusoidal wave.
     *  Loops can also be defined to repeat a given sequence of items more than once,
     *  e.g. sequence 0123232345 can be reduced to 012345 where item 3 has \p nextItem set to 2 and
     *  repsNum set to 3
     *
     * \param itemIdx [in] Index of the current protocol item.
     * \param nextItemIdx [in] Index of the protocol item that will follow, i.e. used as a goto to create loops.
     * \param loopReps [in] Number of loop repetitions before moving on.
     * \param applyStepsFlag [in] 0x0: each repetition is a replica; 0x1 each repetition increases stepped parameters by 1 step.
     * \param i0 [in] Current offset.
     * \param i0Step [in] Current step.
     * \param iAmp [in] Current amplitude.
     * \param iAmpStep [in] Current amplitude step.
     * \param f0 [in] Oscillation frequency.
     * \param f0Step [in] Oscillation frequency step.
     * \param vHalfFlag [in] 0x0: do not add vHalfFlag to this item; 0x1 add vHalfFlag to this item.
     * \param activeDigitalOutputs [in] Vector (could be empty) of the indexes of the digital outputs that must be logically high during the item execution.
     * \note Items that do not end a loop must have \p nextItemIdx = \<actual item\> + 1 and \p loopReps = 1.
     * \return Error code.
     */
    virtual ErrorCodes_t setCurrentProtocolSin(uint16_t itemIdx, uint16_t nextItemIdx, uint16_t loopReps, bool applyStepsFlag, Measurement_t i0, Measurement_t i0Step, Measurement_t iAmp, Measurement_t iAmpStep, Measurement_t f0, Measurement_t f0Step, bool cHalfFlag, std::vector <uint16_t> activeDigitalOutputs = {});

    /*! \brief Describes the structure of an incoming state array.
     *
     * \param numberOfStates [in] Number of states.
     * \param initialState [in] Index of the starting state.
     * \param reactionTime [in] Duration of the averaging window used to prefilter the data.
     * \return Error code.
     */
    virtual ErrorCodes_t setStateArrayStructure(int numberOfStates, int initialState, Measurement_t reactionTime);

    /*! \brief Sets a state array new state.
     *
     * \param stateIdx [in] Index of the state.
     * \param voltage [in] Voltage to be applied.
     * \param timeoutStateFlag [in] True if the state can be left after a timeout condition; false otherwise.
     * \param timeout [in] Time to leave a timeout state.
     * \param timeoutState [in] New state after timeout.
     * \param minTriggerValue [in] Lower threshold for a trigger state.
     * \param maxTriggerValue [in] Upper threshold for a trigger state.
     * \param triggerState [in] New state after trigger.
     * \param triggerFlag [in] True if the state can be left after a trigger condition; false otherwise.
     * \param deltaFlag [in] True if the trigger thresholds are referred to the baseline; False if they are absolute values.
     * \return Error code.
     */
    virtual ErrorCodes_t setStateArrayState(int stateIdx, Measurement_t voltage, bool timeoutStateFlag, Measurement_t timeout, int timeoutState, Measurement_t minTriggerValue, Measurement_t maxTriggerValue, int triggerState, bool triggerFlag, bool deltaFlag);

    /*! \brief Sets a state array new state.
     *  \deprecated Misspelled name kept for backward compatibility, use setStateArrayState instead.
     *
     * \param stateIdx [in] Index of the state.
     * \param voltage [in] Voltage to be applied.
     * \param timeoutStateFlag [in] True if the state can be left after a timeout condition; false otherwise.
     * \param timeout [in] Time to leave a timeout state.
     * \param timeoutState [in] New state after timeout.
     * \param minTriggerValue [in] Lower threshold for a trigger state.
     * \param maxTriggerValue [in] Upper threshold for a trigger state.
     * \param triggerState [in] New state after trigger.
     * \param triggerFlag [in] True if the state can be left after a trigger condition; false otherwise.
     * \param deltaFlag [in] True if the trigger thresholds are referred to the baseline; False if they are absolute values.
     * \return Error code.
     */
    [[deprecated("use setStateArrayState")]]
    ErrorCodes_t setSateArrayState(int stateIdx, Measurement_t voltage, bool timeoutStateFlag, Measurement_t timeout, int timeoutState, Measurement_t minTriggerValue, Measurement_t maxTriggerValue, int triggerState, bool triggerFlag, bool deltaFlag) {
        return this->setStateArrayState(stateIdx, voltage, timeoutStateFlag, timeout, timeoutState, minTriggerValue, maxTriggerValue, triggerState, triggerFlag, deltaFlag);
    }

    /*! \brief Enable state arrays for a given channel
     *
     * \param chIdx [in] Index of the channel.
     * \param enabledFlag [in] True to run the state arrays on the selected channel; False to disable the state arrays for the selected channel.
     * \return Error code.
     */
    virtual ErrorCodes_t setStateArrayEnabled(int chIdx, bool enabledFlag);

    /*! \brief Turn on/off a specific compensation.
     *
     * \param channelIndexes [in] Channel indexes.
     * \param type [in] compensation type to enable.
     * \param onValues [in] Array of booleans, one for each channel: True to turn the compensation on, false to turn it off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t enableCompensation(std::vector <uint16_t> channelIndexes, CompensationTypes_t type, std::vector <bool> onValues, bool applyFlag);

    /*! \brief Turn on/off the voltage clamp compesantions for each channel.
     *
     * \param onValue [in] True to turn the voltage clamp compensations on, false to turn them off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t enableVcCompensations(bool enable, bool applyFlag);

    /*! \brief Turn on/off the current clamp compesantions for each channel.
     *
     * \param onValue [in] True to turn the current clamp compensations on, false to turn them off.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t enableCcCompensations(bool enable, bool applyFlag);

    /*! \brief Sets the value for a specific compensation.
     *
     * \param channelIndexes [in] Array/vector of channel indexes.
     * \param paramToUpdate [in] Compensation parameter to be updated.
     * \param newParamValues [in] Array/vector of compensation values.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCompValues(std::vector <uint16_t> channelIndexes, CompensationUserParams_t paramToUpdate, std::vector <double> newParamValues, bool applyFlag);

    /*! \brief Sets the range for a specific compensation when more than one is available.
     *  \note If an invalide range index is provided than the range is selected automatically based on the compensation value.
     *
     * \param channelIndexes [in] Array/vector of channel indexes.
     * \param paramToUpdate [in] Compensation parameter to be updated.
     * \param newRanges [in] Array/vector of compensation range indexes.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCompRanges(std::vector <uint16_t> channelIndexes, CompensationUserParams_t paramToUpdate, std::vector <uint16_t> newRanges, bool applyFlag);

    /*! \brief Set options for a specific compensation.
     *
     * \param channelIndexes [in] Channel indexes.
     * \param type [in] compensation type to configure.
     * \param optionIndexes [in] Option indexes.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCompOptions(std::vector <uint16_t> channelIndexes, CompensationTypes_t type, std::vector <uint16_t> options, bool applyFlag);

    /*! Device specific controls */

    /*! \brief Set cooling fans speed.
     *
     * \param speed [in] Desired speed.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCoolingFansSpeed(Measurement_t speed, bool applyFlag);

    /*! \brief Set and/or activate temperature control.
     *
     * \param temperature [in] Desired temperature.
     * \param enabled [in] true: temperature control active; false: temperature control disabled.
     * \return Error code.
     */
    virtual ErrorCodes_t setTemperatureControl(Measurement_t temperature, bool enabled);

    /*! \brief Set temperature control PID parameters.
     *
     * \param params [in] Struct with PID parameters.
     * \return Error code.
     */
    virtual ErrorCodes_t setTemperatureControlPid(PidParams_t params);

    /*! \brief Send an SPI command.
     *
     * \param command [in] Command code.
     * \param dataLoad [in] Data load. If the command is a read command.
     * \note If command encodes a read command keep dataLoadwill be ignored, and the reply will be returned in the next MsgTypeIdSpiDataLoad message.
     * \return Error code.
     */
    virtual ErrorCodes_t sendSpiCommand(uint32_t command, uint32_t dataLoad);

    /*! \brief Set a custom flag.
     *
     * \param idx [in] Index of the flag to be set.
     * \param flag [in] Value for the flag.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCustomFlag(uint16_t idx, bool flag, bool applyFlag);

    /*! \brief Set a custom multivalued option.
     *
     * \param idx [in] Index of the option to be set.
     * \param value [in] Value for the option.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCustomOption(uint16_t idx, uint16_t value, bool applyFlag);

    /*! \brief Set a custom double value.
     *
     * \param idx [in] Index of the value to be set.
     * \param value [in] Value to be set.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setCustomDouble(uint16_t idx, double value, bool applyFlag);

    /*! \brief Set a debug bit.
     *  \note Debug command.
     *
     * \param wordOffset [in] word of the debug bit to be modified.
     * \param bitOffset [in] debug bit to be modified.
     * \param status [in] new status of the debug bit.
     * \param applyFlag [in] true: immediately submit the command to the device; false: submit together with the next command.
     * \return Error code.
     */
    virtual ErrorCodes_t setDebugBit(uint16_t wordOffset, uint16_t bitOffset, bool status, bool applyFlag = true);

    /*! \brief Set a debug word.
     *  \note Debug command.
     *
     * \param wordOffset [in] word of the debug bit to be modified.
     * \param word value [in] new value for the debug word.
     * \return Error code.
     */
    virtual ErrorCodes_t setDebugWord(uint16_t wordOffset, uint16_t wordValue);

    /*! \brief Set a debug trigger.
     *  \note Debug command.
     *
     * \param bitOffset [in] bit corresponding to the trigger to be set.
     * \return Error code.
     */
    virtual ErrorCodes_t setDebugTrigger(uint16_t bitOffset);

    /****************\
     *  Rx methods  *
    \****************/

    /*! \brief Get the serial number of the connected device.
     *
     * \param serialNumber [out] Serial number of the connected device.
     * \return Success if a device was succesfully connected via the connectDevice method.
     */
    ErrorCodes_t getSerialNumber(std::string &serialNumber);

    /*! \brief Get the device's boards models.
     *
     * \param boards [out] Vector of device's boards models.
     * \return Error code.
     */
    ErrorCodes_t getBoards(std::vector <BoardModel *> &boards);

    /*! \brief Get the device's channels models.
     *
     * \param channels [out] Vector of device's channels models.
     * \return Error code.
     */
    ErrorCodes_t getChannels(std::vector <ChannelModel *> &channels);

    /*! \brief Get the size of the buffer to be passed to getNextMessage.
     *  \note The buffer consists of int16 words, so the buffer expressed in bytes is twice as large
     *
     * \param size [out] Size of the buffer to be passed to getNextMessage.
     * \return Error code.
     */
    ErrorCodes_t getRxDataBufferSize(uint32_t &size);

    /*! \brief Allocates the memory of the buffer to be passed to getNextMessage.
     *  \note Call this method before using getNextMessage. Alternatively allocate a int16_t buffer
     *  with the size returned by getRxDataBufferSize.
     *
     * \param data [out] Buffer to be passed to getNextMessage.
     * \return Error code.
     */
    ErrorCodes_t allocateRxDataBuffer(int16_t * &data);

    /*! \brief Frees the memory of the buffer to be passed to getNextMessage.
     *  \note Call this method after the last usage of getNextMessage. Alternatively free
     *  the buffer used.
     *
     * \param data [out] Buffer to be passed to getNextMessage.
     * \return Error code.
     */
    ErrorCodes_t deallocateRxDataBuffer(int16_t * &data);

    /*! \brief Get the next message from the queue sent by the connected device.
     *
     * \param rxOutput [out] Struct containing info on the received message.
     * \param data [out] array of output data.
     * \param type [in] desired data type. If specified, other messages found before the desired type are deleted.
     * \return Error code.
     */
    virtual ErrorCodes_t getNextMessage(RxOutput_t &rxOutput, int16_t * data, MsgTypeId type = MsgTypeIdInvalid);

    /*! \brief Get the last message received of a specific type that was not queued in the main message queue.
     *  \note The last message of a specific type not queued becaused it's disabled with enableRxMessageType can be retrieved via this method.
     *
     * \param rxOutput [out] Struct containing info on the received message.
     * \param data [out] array of output data.
     * \param type [in] desired data type.
     * \return Error code.
     */
    virtual ErrorCodes_t getStoredMessage(RxOutput_t &rxOutput, int16_t * data, MsgTypeId type);

    /*! \brief Purge buffered data.
     *  \note Purges the data stored in the library, but not necessarily the data buffered in the device's memory.
     *
     * \return Error code.
     */
    virtual ErrorCodes_t purgeData();

    /*! \brief Convert a voltage value returned by getNextMessage from integer to floating point.
     * \note To be used for devices which can set a single range to all channels.
     *
     * \param intValue [in] Integer voltage value obtained with the getNextMessage method.
     * \param fltValue [out] Floating point voltage value expressed in the unit of the selected voltage range.
     * \return Error code.
     */
    ErrorCodes_t convertVoltageValue(int16_t intValue, double &fltValue);

    /*! \brief Convert a voltage value returned by getNextMessage from integer to floating point.
     * \note To be used for devices which can set different ranges to different channels.
     *
     * \param intValue [in] Integer voltage value obtained with the getNextMessage method.
     * \param channelIdx [in] Index of the channel.
     * \param fltValue [out] Floating point voltage value expressed in the unit of the selected voltage range.
     * \return Error code.
     */
    ErrorCodes_t convertVoltageValue(int16_t intValue, uint16_t channelIdx, double &fltValue);

    /*! \brief Convert a current value returned by getNextMessage from integer to floating point.
     * \note To be used for devices which can set a single range to all channels.
     *
     * \param intValue [in] Integer current value obtained with the getNextMessage method.
     * \param fltValue [out] Floating point current value expressed in the unit of the selected current range.
     * \return Error code.
     */
    ErrorCodes_t convertCurrentValue(int16_t intValue, double &fltValue);

    /*! \brief Convert a current value returned by getNextMessage from integer to floating point.
     * \note To be used for devices which can set different ranges to different channels.
     *
     * \param intValue [in] Integer current value obtained with the getNextMessage method.
     * \param channelIdx [in] Index of the channel.
     * \param fltValue [out] Floating point current value expressed in the unit of the selected current range.
     * \return Error code.
     */
    ErrorCodes_t convertCurrentValue(int16_t intValue, uint16_t channelIdx, double &fltValue);

    /*! \brief Convert an array of voltage values returned by getNextMessage from integer to floating point.
     *
     * \param intValue [in] Array of integer voltage values obtained with the getNextMessage method.
     * \param fltValue [out] Array of floating point voltage values expressed in the unit of the selected voltage range.
     * \param valuesNum [in] Number of values in the array.
     * \return Error code.
     */
    ErrorCodes_t convertVoltageValues(int16_t * intValues, double * fltValues, int valuesNum);

    /*! \brief Convert an array of current values returned by getNextMessage from integer to floating point.
     *
     * \param intValue [in] Array of integer current values obtained with the getNextMessage method.
     * \param fltValue [out] Array of floating point current values expressed in the unit of the selected current range.
     * \param valuesNum [in] Number of values in the array.
     * \return Error code.
     */
    ErrorCodes_t convertCurrentValues(int16_t * intValues, double * fltValues, int valuesNum);

    /*! \brief Convert an array of temperature values returned by getNextMessage from integer to floating point.
     *
     * \param intValue [in] Array of integer temperature values obtained with the getNextMessage method.
     * \param fltValue [out] Array of floating point temperature values expressed in the unit of the temperature range for the corresponding channel.
     * \note The number of items must match the number of temperature channels.
     * \return Error code.
     */
    ErrorCodes_t convertTemperatureValues(int16_t * intValues, double * fltValues);

    /*! \brief Convert an array of power-on time values returned by getNextMessage from integer to a floating point.
     *
     * \param intValue [in] Array of 2 integer power-on time values obtained with the getNextMessage method.
     * \param fltValue [out] Array of 1 floating point power-on time value expressed in the unit of the power-on time range.
     * \return Error code.
     */
    ErrorCodes_t convertOnTimeValue(int16_t * intValues, double * fltValue);

    /*! \brief Get the current status of the readout offset recalibration algorithm for each channel.
     *
     * \param channelIndexes [in] Vector of channel indexes.
     * \param voltages [out] Array of algorithm status for the selected channels.
     * \return Error code.
     */
    ErrorCodes_t getReadoutOffsetRecalibrationStatuses(std::vector <uint16_t> channelIndexes, std::vector <OffsetRecalibStatus_t> &statuses);

    /*! \brief Get the voltage currently corrected by liquid junction compensation.
     *
     * \param channelIndexes [in] Vector of channel indexes.
     * \param voltages [out] Array of compensated voltages for the selected channels.
     * \return Error code.
     */
    ErrorCodes_t getLiquidJunctionVoltages(std::vector <uint16_t> channelIndexes, std::vector <Measurement_t> &voltages);

    /*! \brief Get the current status of liquid junction compensation algorithm for each channel.
     *
     * \param channelIndexes [in] Vector of channel indexes.
     * \param voltages [out] Array of algorithm status for the selected channels.
     * \return Error code.
     */
    ErrorCodes_t getLiquidJunctionStatuses(std::vector <uint16_t> channelIndexes, std::vector <LiquidJunctionStatus_t> &statuses);

    /*! \brief Get the voltage hold tuner features, e.g. ranges, step, ...
     *
     * \param voltageHoldTuner [out] Vector of ranges for VoltageHoldTuner in each stimulus range.
     * \return Error code.
     */
    virtual ErrorCodes_t getVoltageHoldTunerFeatures(std::vector <RangedMeasurement_t> &voltageHoldTuner);

    /*! \brief Get the voltage currently applied by the hold tuner
     *
     * \param voltageHoldTuner [out] Vector of measurements.
     * \return Error code.
     */
    virtual ErrorCodes_t getVoltageHoldTuner(std::vector <Measurement_t> &voltages);

    /*! \brief Get the voltage half features, e.g. ranges, step, ...
     *
     * \param voltageHalf [out] Vector of ranges for VoltageHalf in each stimulus range.
     * \return Error code.
     */
    virtual ErrorCodes_t getVoltageHalfFeatures(std::vector <RangedMeasurement_t> &voltageHalfTuner);

    /*! \brief Get the current hold tuner features, e.g. ranges, step, ...
     *
     * \param currentHoldTuner [out] Vector of ranges for CurrentHoldTuner in each stimulus range.
     * \return Error code.
     */
    virtual ErrorCodes_t getCurrentHoldTunerFeatures(std::vector <RangedMeasurement_t> &currentHoldTuner);

    /*! \brief Get the current half features, e.g. ranges, step, ...
     *
     * \param currentHalfTuner [out] Vector of ranges for CurrentHalf in each stimulus range.
     * \return Error code.
     */
    virtual ErrorCodes_t getCurrentHalfFeatures(std::vector <RangedMeasurement_t> &currentHalfTuner);

    /*! \brief Get the voltage ramp tuner features, e.g. ranges, step, ...
     *
     * \param voltageRanges [out] Vector of ranges for the ramp voltage in each stimulus range.
     * \param durationRange [out] Range for the ramp duration.
     * \return Error code.
     */
    virtual ErrorCodes_t getVoltageRampTunerFeatures(std::vector <RangedMeasurement_t> &voltageRanges, RangedMeasurement_t &durationRange);

    /*! \brief Get the liquid junction voltage ranges.
     *
     * \param ranges [out] Vector of ranges for liquid junction compensation.
     * \return Error code.
     */
    virtual ErrorCodes_t getLiquidJunctionRangesFeatures(std::vector <RangedMeasurement_t> &ranges);

    /*! \brief Get the availability of voltage stimulation for gate controls.
     *  \param Only available for few devices.
     *
     * \return Sucecss if the device has the voltage stimulation for the gate controls.
     */
    virtual ErrorCodes_t hasGateVoltages();

    /*! \brief Get the availability of voltage stimulation for source controls.
     *  \param Only available for few devices.
     *
     * \return Sucecss if the device has the voltage stimulation for the source controls.
     */
    virtual ErrorCodes_t hasSourceVoltages();

    /*! \brief Get the range of the voltage stimulation for gate controls.
     *
     * \param range [out] Range of the voltage stimulation for the gate controls.
     * \return Error code.
     */
    virtual ErrorCodes_t getGateVoltagesFeatures(RangedMeasurement_t &range);

    /*! \brief Get the range of the voltage stimulation for source controls.
     *
     * \param range [out] Range of the voltage stimulation for the source controls.
     * \return Error code.
     */
    virtual ErrorCodes_t getSourceVoltagesFeatures(RangedMeasurement_t &range);

    /*! \brief Get the number of channels for the device.
     *
     * \param voltageChannelNumber [out] Number of voltage channels.
     * \param currentChannelNumber [out] Number of current channels.
     * \return Error code.
     */
    ErrorCodes_t getChannelNumberFeatures(uint16_t &voltageChannelNumber, uint16_t &currentChannelNumber);

    /*! \brief Get the number of channels for the device.
     *
     * \param voltageChannelNumber [out] Number of voltage channels.
     * \param currentChannelNumber [out] Number of current channels.
     * \return Error code.
     */
    ErrorCodes_t getChannelNumberFeatures(int &voltageChannelNumber, int &currentChannelNumber);

    /*! \brief Get the number of channels for the device.
     *
     * \param voltageChannelNumber [out] Number of voltage channels.
     * \param currentChannelNumber [out] Number of current channels.
     * \param gpChannelNumber [out] Number of general purpose channels.
     * \return Error code.
     */
    ErrorCodes_t getChannelNumberFeatures(int &voltageChannelNumber, int &currentChannelNumber, int &gpChannelNumber);

    /*! \brief Get the available data sources for all channels type.
     * \note Unavailable sources have index -1.
     *
     * \param voltageSourcesIdxs [out] Indexes of the available data sources to be used for voltage channels.
     * \param currentSourcesIdxs [out] Indexes of the available data sources to be used for current channels.
     * \return Error code.
     */
    ErrorCodes_t getAvailableChannelsSourcesFeatures(ChannelSources_t &voltageSourcesIdxs, ChannelSources_t &currentSourcesIdxs);

    /*! \brief return wether or not a device is capable of episodic plot.
     *
     * \return Success True if the device is capable of episodic plot.
     */
    ErrorCodes_t isEpisodic();

    /*! \brief return wether or not a device provides proper header packets.
     *
     * \return Success if the device provides proper header packets.
     */
    ErrorCodes_t hasProperHeaderPackets();

    /*! \brief Get the number of boards for the device.
     *
     * \param boardsNumber [out] Number of current channels.
     * \return Error code.
     */
    ErrorCodes_t getBoardsNumberFeatures(uint16_t &boardsNumber);

    /*! \brief Get the number of boards for the device.
     *
     * \param boardsNumber [out] Number of current channels.
     * \return Error code.
     */
    ErrorCodes_t getBoardsNumberFeatures(int &boardsNumberFeatures);

    /*! \brief Get the clamping modalities available for the device.
     *
     * \param clampingModalities [out] Array containing all the available clamping modalities.
     * \return Error code.
     */
    ErrorCodes_t getClampingModalitiesFeatures(std::vector <ClampingModality_t> &clampingModalities);

    /*! \brief Get the clamping modality currently set.
     *
     * \param clampingModality [out] Currently set clamping modality.
     * \return Error code.
     */
    ErrorCodes_t getClampingModality(ClampingModality_t &clampingModality);

    /*! \brief Get the clamping modality currently set.
     *
     * \param idx [out] Index of the currently set clamping modality.
     * \return Error code.
     */
    ErrorCodes_t getClampingModalityIdx(uint32_t &idx);

    /*! \brief Check if the device can set different current ranges for different channels in voltage clamp.
     *
     * \return Success if the device can set different current ranges for different channels in voltage clamp.
     */
    virtual ErrorCodes_t hasIndependentVCCurrentRanges();

    /*! \brief Check if the device can set different voltage ranges for different channels in current clamp.
     *
     * \return Success if the device can set different voltage ranges for different channels in current clamp.
     */
    virtual ErrorCodes_t hasIndependentCCVoltageRanges();

    /*! \brief Get the current ranges available in voltage clamp for the device.
     *  \deprecated
     *
     * \param currentRanges [out] Array containing all the available current ranges in voltage clamp.
     * \param defaultRangeIdx [out] Default index
     * \note returns the default index only for channel 0 in case the ranges can be set independently
     * \return Error code.
     */
    ErrorCodes_t getVCCurrentRanges(std::vector <RangedMeasurement_t> &currentRanges, uint16_t &defaultRangeIdx);

    /*! \brief Get the current ranges available in voltage clamp for the device.
     *
     * \param currentRanges [out] Array containing all the available current ranges in voltage clamp.
     * \param defaultRangeIdx [out] Default index
     * \return Error code.
     */
    ErrorCodes_t getVCCurrentRanges(std::vector <RangedMeasurement_t> &currentRanges, std::vector <uint16_t> &defaultRangeIdxs);

    /*! \brief Get the voltage ranges available in voltage clamp for the device.
     *
     * \param voltageRanges [out] Array containing all the available voltage ranges in voltage clamp.
     * \param defaultRangeIdx [out] Default index
     * \return Error code.
     */
    ErrorCodes_t getVCVoltageRanges(std::vector <RangedMeasurement_t> &voltageRanges, uint16_t &defaultRangeIdx);

    /*! \brief Get the current ranges available in current clamp for the device.
     *
     * \param currentRanges [out] Array containing all the available current ranges in current clamp.
     * \param defaultRangeIdx [out] Default index
     * \return Error code.
     */
    ErrorCodes_t getCCCurrentRanges(std::vector <RangedMeasurement_t> &currentRanges, uint16_t &defaultRangeIdx);

    /*! \brief Get the voltage ranges available in current clamp for the device.
     *
     * \param voltageRanges [out] Array containing all the available voltage ranges in current clamp.
     * \param defaultRangeIdx [out] Default index
     * \return Error code.
     */
    ErrorCodes_t getCCVoltageRanges(std::vector <RangedMeasurement_t> &voltageRanges, uint16_t &defaultRangeIdx);

    /*! \brief Get the current range currently applied for voltage clamp.
     * \note usable only for devices which cannot set different ranges to different channels.
     *
     * \param range [out] Current range currently applied for voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getVCCurrentRange(RangedMeasurement_t &range);

    /*! \brief Get the current ranges currently applied for voltage clamp.
     *
     * \param range [out] Current range currently applied for voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getVCCurrentRange(std::vector <RangedMeasurement_t> &ranges);

    /*! \brief Get the voltage range currently applied for voltage clamp.
     *
     * \param range [out] Voltage range currently applied for voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getVCVoltageRange(RangedMeasurement_t &range);

    /*! \brief Get the voltage range currently applied for the liquid junction in voltage clamp.
     *
     * \param range [out] Voltage range currently applied for the liquid junction in voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getLiquidJunctionRange(RangedMeasurement_t &range);

    /*! \brief Get the current range currently applied for current clamp.
     *
     * \param range [out] Current range currently applied for current clamp.
     * \return Error code.
     */
    ErrorCodes_t getCCCurrentRange(RangedMeasurement_t &range);

    /*! \brief Get the voltage range currently applied for current clamp.
     * \note usable only for devices which cannot set different ranges to different channels.
     *
     * \param range [out] Voltage range currently applied for current clamp.
     * \return Error code.
     */
    ErrorCodes_t getCCVoltageRange(RangedMeasurement_t &range);

    /*! \brief Get the voltage ranges currently applied for current clamp.
     *
     * \param range [out] Voltage range currently applied for current clamp.
     * \return Error code.
     */
    ErrorCodes_t getCCVoltageRange(std::vector <RangedMeasurement_t> &ranges);

    /*! \brief Get the current range currently applied for voltage clamp.
     * \note usable only for devices which cannot set different ranges to different channels.
     *
     * \param idx [out] Index of the current range currently applied for voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getVCCurrentRangeIdx(uint32_t &idx);

    /*! \brief Get the current ranges currently applied for voltage clamp.
     *
     * \param idxs [out] Index of the current range currently applied for voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getVCCurrentRangeIdx(std::vector <uint32_t> &idxs);

    /*! \brief Get the voltage range currently applied for voltage clamp.
     *
     * \param idx [out] Index of the voltage range currently applied for voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getVCVoltageRangeIdx(uint32_t &idx);

    /*! \brief Get the current range currently applied for current clamp.
     *
     * \param idx [out] Index of the current range currently applied for current clamp.
     * \return Error code.
     */
    ErrorCodes_t getCCCurrentRangeIdx(uint32_t &idx);

    /*! \brief Get the voltage range currently applied for current clamp.
     * \note usable only for devices which cannot set different ranges to different channels.
     *
     * \param idx [out] Index of the voltage range currently applied for current clamp.
     * \return Error code.
     */
    ErrorCodes_t getCCVoltageRangeIdx(uint32_t &idx);

    /*! \brief Get the voltage ranges currently applied for current clamp.
     *
     * \param idxs [out] Index of the voltage range currently applied for current clamp.
     * \return Error code.
     */
    ErrorCodes_t getCCVoltageRangeIdx(std::vector <uint32_t> &idxs);

    /*! \brief Get the voltage range currently applied independently of the clamping modality.
     * \note usable only for devices which cannot set different ranges to different channels.
     *
     * \param range [out] Voltage range currently applied.
     * \return Error code.
     */
    ErrorCodes_t getVoltageRange(RangedMeasurement_t &range);

    /*! \brief Get the voltage range currently applied independently of the clamping modality.
     *
     * \param ranges [out] Voltage range currently applied.
     * \return Error code.
     */
    ErrorCodes_t getVoltageRange(std::vector <RangedMeasurement_t> &ranges);

    /*! \brief Get the current range currently applied independently of the clamping modality.
     * \note usable only for devices which cannot set different ranges to different channels.
     *
     * \param range [out] Current range currently applied.
     * \return Error code.
     */
    ErrorCodes_t getCurrentRange(RangedMeasurement_t &range);

    /*! \brief Get the current range currently applied independently of the clamping modality.
     *
     * \param ranges [out] Current range currently applied.
     * \return Error code.
     */
    ErrorCodes_t getCurrentRange(std::vector <RangedMeasurement_t> &ranges);

    /*! \brief Get the max current range for voltage clamp.
     *
     * \param range [out] Max current range for voltage clamp.
     * \param idx [out] Index of the max current range for voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getMaxVCCurrentRange(RangedMeasurement_t &range, uint32_t &idx);

    /*! \brief Get the min current range for voltage clamp.
     *
     * \param range [out] Min current range for voltage clamp.
     * \param idx [out] Index of the min current range for voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getMinVCCurrentRange(RangedMeasurement_t &range, uint32_t &idx);

    /*! \brief Get the max voltage range for voltage clamp.
     *
     * \param range [out] Max voltage range for voltage clamp.
     * \param idx [out] Index of the max voltage range for voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getMaxVCVoltageRange(RangedMeasurement_t &range, uint32_t &idx);

    /*! \brief Get the min voltage range for voltage clamp.
     *
     * \param range [out] Min voltage range for voltage clamp.
     * \param idx [out] Index of the min voltage range for voltage clamp.
     * \return Error code.
     */
    ErrorCodes_t getMinVCVoltageRange(RangedMeasurement_t &range, uint32_t &idx);

    /*! \brief Get the max current range for current clamp.
     *
     * \param range [out] Max current range for current clamp.
     * \param idx [out] Index of the max current range for current clamp.
     * \return Error code.
     */
    ErrorCodes_t getMaxCCCurrentRange(RangedMeasurement_t &range, uint32_t &idx);

    /*! \brief Get the min current range for current clamp.
     *
     * \param range [out] Min current range for current clamp.
     * \param idx [out] Index of the min current range for current clamp.
     * \return Error code.
     */
    ErrorCodes_t getMinCCCurrentRange(RangedMeasurement_t &range, uint32_t &idx);

    /*! \brief Get the max voltage range for current clamp.
     *
     * \param range [out] Max voltage range for current clamp.
     * \param idx [out] Index of the max voltage range for current clamp.
     * \return Error code.
     */
    ErrorCodes_t getMaxCCVoltageRange(RangedMeasurement_t &range, uint32_t &idx);

    /*! \brief Get the min voltage range for current clamp.
     *
     * \param range [out] Min voltage range for current clamp.
     * \param idx [out] Index of the min voltage range for current clamp.
     * \return Error code.
     */
    ErrorCodes_t getMinCCVoltageRange(RangedMeasurement_t &range, uint32_t &idx);

    /*! \brief Get information on the temperature channels.
     *
     * \param names [out] Array containing the name of each temperature channel.
     * \param ranges [out] Array containing the range for each temperature channel.
     *
     * \return Error code.
     */
    ErrorCodes_t getTemperatureChannelsFeatures(std::vector <std::string> &names, std::vector <RangedMeasurement_t> &ranges);

    /*! \brief Get information on the power-on time readout.
     *
     * \param range [out] Range of the power-on time readout.
     *
     * \return Error code.
     */
    ErrorCodes_t getOnTimeFeatures(RangedMeasurement_t &range);

    /*! \brief Get the sampling rates available for the device.
     *
     * \param samplingRates [out] Array containing all the available sampling rates.
     * \return Error code.
     */
    ErrorCodes_t getSamplingRatesFeatures(std::vector <Measurement_t> &samplingRates);

    /*! \brief Get the currently applied sampling rate.
     *
     * \param samplingRate [out] Currently applied sampling rate.
     * \return Error code.
     */
    ErrorCodes_t getSamplingRate(Measurement_t &samplingRate);

    /*! \brief Get the currently applied sampling rate.
     *
     * \param idx [out] Index of the currently applied sampling rate.
     * \return Error code.
     */
    ErrorCodes_t getSamplingRateIdx(uint32_t &idx);

    /*! \brief Get the sampling rates available for the device.
     *  \deprecated Use getSamplingRatesFeatures instead
     *
     * \param samplingRates [out] Array containing all the available sampling rates
     * \return Error code.
     */
    ErrorCodes_t getRealSamplingRatesFeatures(std::vector <Measurement_t> &realSamplingRates);

    /*! \brief Get the ASIC's clock dividers available for the device.
     *
     * \param clockDividers [out] Array containing all the available clock dividers.
     * \return Error code.
     */
    ErrorCodes_t getClockDividers(std::vector <uint32_t> &clockDividers);

    /*! \brief Get the currently applied ASIC's clock divider.
     *
     * \param clockDivider [out] Currently applied clock divider.
     * \return Error code.
     */
    ErrorCodes_t getClockDividers(uint32_t &clockDivider);

    /*! \brief Get the currently applied clock divider.
     *
     * \param idx [out] Index of the currently applied clock divider.
     * \return Error code.
     */
    ErrorCodes_t getClockDividerIdx(uint32_t &idx);

    /*! \brief Get the max downsampling ratio.
     *
     * \param ratio [out] Max downsampling ratio.
     * \return Error code.
     */
    ErrorCodes_t getMaxDownsamplingRatioFeature(uint32_t &ratio);

    /*! \brief Get the currently applied downsampling ratio.
     *
     * \param ratio [out] Currently applied downsampling ratio.
     * \return Error code.
     */
    ErrorCodes_t getDownsamplingRatio(uint32_t &ratio);

    /*! \brief Get the available options for the voltage stimulus low pass filter.
     *
     * \param filters [out] Available options for the voltage stimulus low pass filter.
     * \return Error code.
     */
    ErrorCodes_t getVCVoltageFilters(std::vector <Measurement_t> &filters);

    /*! \brief Get the available options for the current readout low pass filter.
     *
     * \param filters [out] Available options for the current readout low pass filter.
     * \note This option is usually optimally set by the commlib depending on the selected sampling rate.
     * \return Error code.
     */
    ErrorCodes_t getVCCurrentFilters(std::vector <Measurement_t> &filters);

    /*! \brief Get the available options for the voltage readout low pass filter.
     *
     * \param filters [out] Available options for the voltage readout low pass filter.
     * \note This option is usually optimally set by the commlib depending on the selected sampling rate.
     * \return Error code.
     */
    ErrorCodes_t getCCVoltageFilters(std::vector <Measurement_t> &filters);

    /*! \brief Get the available options for the current stimulus low pass filter.
     *
     * \param filters [out] Available options for the current stimulus low pass filter.
     * \return Error code.
     */
    ErrorCodes_t getCCCurrentFilters(std::vector <Measurement_t> &filters);

    /*! \brief Get the currently applied low pass filter for the voltage stimulus.
     *
     * \param filter [out] Currently applied low pass filter for the voltage stimulus.
     * \return Error code.
     */
    ErrorCodes_t getVCVoltageFilter(Measurement_t &filter);

    /*! \brief Get the currently applied low pass filter for the current readout.
     *
     * \param filter [out] Currently applied low pass filter for the current readout.
     * \return Error code.
     */
    ErrorCodes_t getVCCurrentFilter(Measurement_t &filter);

    /*! \brief Get the currently applied low pass filter for the voltage readout.
     *
     * \param filter [out] Currently applied low pass filter for the voltage readout.
     * \return Error code.
     */
    ErrorCodes_t getCCVoltageFilter(Measurement_t &filter);

    /*! \brief Get the currently applied low pass filter for the current stimulus.
     *
     * \param filter [out] Currently applied low pass filter for the current stimulus.
     * \return Error code.
     */
    ErrorCodes_t getCCCurrentFilter(Measurement_t &filter);

    /*! \brief Get the currently applied low pass filter for the voltage stimulus.
     *
     * \param idx [out] Index of the currently applied low pass filter for the voltage stimulus.
     * \return Error code.
     */
    ErrorCodes_t getVCVoltageFilterIdx(uint32_t &idx);

    /*! \brief Get the currently applied low pass filter for the current readout.
     *
     * \param idx [out] Index of the currently applied low pass filter for the current readout.
     * \return Error code.
     */
    ErrorCodes_t getVCCurrentFilterIdx(uint32_t &idx);

    /*! \brief Get the currently applied low pass filter for the voltage readout.
     *
     * \param idx [out] Index of the currently applied low pass filter for the voltage readout.
     * \return Error code.
     */
    ErrorCodes_t getCCVoltageFilterIdx(uint32_t &idx);

    /*! \brief Get the currently applied low pass filter for the current stimulus.
     *
     * \param idx [out] Index of the currently applied low pass filter for the current stimulus.
     * \return Error code.
     */
    ErrorCodes_t getCCCurrentFilterIdx(uint32_t &idx);

    /*! \brief Check if the channels have controllable input switches.
     *
     * \return Success if the device has controllable input switches.
     */
    virtual ErrorCodes_t hasChannelSwitches();

    /*! \brief Get the stimulus block size, i.e. the number of channels that share the stimulus.
     *
     * \param blockSize [out] The channels consist of blocks of size blockSize; within each block the stimulus has the same value and cannot be set independently.
     * \return Error code.
     */
    virtual ErrorCodes_t getStimulusBlockSize(uint32_t &blockSize);

    /*! \brief Check if the device can selectively stop the stimulation on channels.
     *
     * \return Success if the device can selectively stop the stimulation on channels.
     */
    virtual ErrorCodes_t hasStimulusSwitches();

    /*! \brief Check if the channels have controllable input switches.
     *
     * \return Success if the device has controllable input switches.
     */
    virtual ErrorCodes_t hasOffsetCompensation();

    /*! \brief Check if the device can selectively apply the half stimulation value on channels.
     *
     * \return Success if the device can selectively apply the half stimulation value on channels.
     */
    virtual ErrorCodes_t hasStimulusHalf();

    /*! \brief Get the voltage range for voltage protocols.
     *
     * \param rangeIdx [in] Index of the voltage range to get info about.
     * \param range [out] Structure containing min voltage, max voltage and voltage step.
     * \return Error code.
     */
    ErrorCodes_t getVoltageProtocolRangeFeature(uint16_t rangeIdx, RangedMeasurement_t &range);

    /*! \brief Get the current range for current protocols.
     *
     * \param rangeIdx [in] Index of the current range to get info about.
     * \param range [out] Structure containing min current, max current and current step.
     * \return Error code.
     */
    ErrorCodes_t getCurrentProtocolRangeFeature(uint16_t rangeIdx, RangedMeasurement_t &range);

    /*! \brief Get the time range for voltage and current protocols.
     *
     * \param range [out] Structure containing min time, max time and time step.
     * \return Error code.
     */
    ErrorCodes_t getTimeProtocolRangeFeature(RangedMeasurement_t &range);

    /*! \brief Get the frequency range for voltage and current sinusoidal protocols.
     *
     * \param range [out] Structure containing min frequency, max frequency and frequency step.
     * \return Error code.
     */
    ErrorCodes_t getFrequencyProtocolRangeFeature(RangedMeasurement_t &range);

    /*! \brief Tell how many protocol items the device can memorize.
     *
     * \param num [out] Maximum number of protocol items.
     * \return Error code.
     */
    ErrorCodes_t getMaxProtocolItemsFeature(uint32_t &num);

    /*! \brief Check if the device can apply stimulation protocols.
     *
     * \return Success if the device can apply stimulation protocols.
     */
    ErrorCodes_t hasProtocols();

    /*! \brief Tell if the device implements step protocol items.
     *
     * \return Success if the device implements step protocol items.
     */
    ErrorCodes_t hasProtocolStepFeature();

    /*! \brief Tell if the device implements ramp protocol items.
     *
     * \return Success if the device implements ramp protocol items.
     */
    ErrorCodes_t hasProtocolRampFeature();

    /*! \brief Tell if the device implements sin protocol items.
     *
     * \return Success if the device implements sin protocol items.
     */
    ErrorCodes_t hasProtocolSinFeature();

    /*! \brief Check if the device implements stateArrays.
     *
     * \return Success if the device implements stateArrays.
     */
    virtual ErrorCodes_t isStateArrayAvailable();

    /*! \brief Get information on zap pulses implementation.
     *
     * \param durationRange [out] Duraton range for the zap pulse
     * \return Success if the device implements zap pulses.
     */
    virtual ErrorCodes_t getZapFeatures(RangedMeasurement_t &durationRange);

    /*! \brief Get information on the status of the device's calibration.
     *
     * \return Success if the device could succesfully load the calibration parameters.
     */
    virtual ErrorCodes_t getCalibrationStatus();

    /*! \brief Get a structure containing the calibration parameters.
     *
     * \param calibParams [out] calibration parameters.
     * \return Error code.
     */
    virtual ErrorCodes_t getCalibParams(CalibrationParams_t &calibParams);

    /*! \brief Get a list of the filenames of the calibration files.
     *
     * \param calibFileNames [out] Calibration file names.
     * \return Error code.
     */
    virtual ErrorCodes_t getCalibFileNames(std::vector <std::string> &calibFileNames);

    /*! \brief Get flags indicating if the calibration files were correctly loaded.
     *
     * \param calibFilesFlags [out] Vector of vector of flags indicating if the calibration files were correctly parsed.
     * The external vector has an item for each clamping modality, the internal vectors has an item for each calibration parameters family, e.g. voltage clamp current gains.
     * \return Error code.
     */
    virtual ErrorCodes_t getCalibFilesFlags(std::vector <std::vector <bool> > &calibFilesFlags);

    /*! \brief Get the directory of the calibration mapping file.
     *
     * \param dir [out] Directory of the calibration mapping file.
     * \return Error code.
     */
    virtual ErrorCodes_t getCalibMappingFileDir(std::string &dir);

    /*! \brief Get the full path of the calibration mapping file.
     *
     * \param dir [out] Full path of the calibration mapping file.
     * \return Error code.
     */
    virtual ErrorCodes_t getCalibMappingFilePath(std::string &path);

    /*! \brief Configure the device to enable read/write of the calibration eeprom.
     *
     * \param calibModeFlag [in] true to enable the calibration mode; false to return to normal operation mode.
     * \return Error code.
     */
    virtual ErrorCodes_t setCalibrationMode(bool calibModeFlag);

    /*! \brief Get calibration eeprom size in bytes.
     *
     * \param size [out] Size of the calibration eeprom in bytes.
     * \return Error code.
     */
    virtual ErrorCodes_t getCalibrationEepromSize(uint32_t &size);

    /*! \brief Write values on calibration eeprom.
     *
     * \param value [in] Values to be written.
     * \param address [in] Addresses in the eeprom memory of the first byte to be written.
     * \param size [in] Numbers of bytes to be written.
     * \return Error code.
     */
    virtual ErrorCodes_t writeCalibrationEeprom(std::vector <uint32_t> value, std::vector <uint32_t> address, std::vector <uint32_t> size);

    /*! \brief Read values from calibration eeprom.
     *
     * \param value [out] Values to be read.
     * \param address [in] Addresses in the eeprom memory of the first byte to be read.
     * \param size [in] Numbers of bytes to be read.
     * \return Error code.
     */
    virtual ErrorCodes_t readCalibrationEeprom(std::vector <uint32_t> &value, std::vector <uint32_t> address, std::vector <uint32_t> size);

    virtual ErrorCodes_t okMoveCalibrationEepromToRams();
    virtual ErrorCodes_t okMoveCalibrationRamsToEeprom();
    virtual ErrorCodes_t okSelectCalibrationRam(uint16_t ramIdx);
    virtual ErrorCodes_t okWriteCalibrationRam(uint16_t address, uint8_t value);
    virtual ErrorCodes_t okReadCalibrationRam();

    /*! \brief Check if the device has a specific compensation parameter.
     *
     * \param feature [in]: Compensation param, e.g. R series correction tau.
     * \return Success if the device implements a control for the specificied parameter.
     */
    ErrorCodes_t hasCompFeature(CompensationUserParams_t feature);

    /*! \brief Get specifications for a specific compensation parameter.
     *
     * \param feature [in]: Compensation param, e.g. R series correction tau.
     * \param compensationRanges [out]: Compensable ranges for each channel (can change depending on other compensation values).
     * \param defaultParamValue [out]: Default value.
     * \return Success if the device implements a control for the specificied parameter.
     */
    virtual ErrorCodes_t getCompFeatures(CompensationUserParams_t feature, std::vector <RangedMeasurement_t> &compensationRanges, double &defaultParamValue);

    /*! \brief Get options for the selected compensation type.
     *
     * \param type [in]: Compensation type, e.g. pipette compensation.
     * \param options [out]: Vector of strings of the available options.
     * \return Success if the device has options for the selected compensation type.
     */
    virtual ErrorCodes_t getCompOptionsFeatures(CompensationTypes_t type, std::vector <std::string> &options);

    /*! \brief Get the state of a compensation type for some channels.
     *
     * \param matrix [in]: Matrix of compensated values; the external vector has an item for each channel,
     * each internal vector has an item for each CompensationUserParams_t.
     * \note columns corresponding to not implemented compensation types are always zero and can be ignored.
     * \note the values might differ from the values set by user because of rounding factors, clipping and interactions with other compensations.
     * \return Success if the device implements any compensation.
     */
    ErrorCodes_t getCompValueMatrix(std::vector <std::vector <double> > &matrix);

    /*! \brief Get the state of a compensation type for some channels.
     *
     * \param channelIndexes [in]: Vector of channel indexes to check.
     * \param type [in]: Compensation type, e.g. pepette compensation.
     * \param onValues [out]: State of the compensation for the selected channels (enabled, disabled).
     * \return Success if the device implements the selected compensation type.
     */
    virtual ErrorCodes_t getCompensationEnables(std::vector <uint16_t> channelIndexes, CompensationTypes_t type, std::vector <bool> &onValues);

    /*! \brief Get the specifications of the control for the selected compensation parameter.
     *
     * \param param [in] Compensation parameter, e.g. pipette capacitance.
     * \param control [out] Specifications of the control for the selected parameter.
     * \return Success if the device implements the selected parameter control.
     */
    virtual ErrorCodes_t getCompensationControl(CompensationUserParams_t param, CompensationControl_t &control);

    /*! Device specific controls */

    /*! \brief Get cooling fans speed.
     *
     * \param range [out] Speed Range.
     * \return Error code.
     */
    virtual ErrorCodes_t getCoolingFansSpeedRange(RangedMeasurement_t &range);

    /*! \brief Get the specifications of the custom controls of type boolean.
     *
     * \param customFlags [out] Names of the controls.
     * \param customFlagsDefault [out] Default values for the controls.
     * \return Success if the device implements any custom boolean control.
     */
    ErrorCodes_t getCustomFlags(std::vector <std::string> &customFlags, std::vector <bool> &customFlagsDefault);

    /*! \brief Get the specifications of the custom controls of type enumerator, i.e. options from a list.
     *
     * \param customOptions [out] Names of the controls.
     * \param customOptionsDescriptions [out] Names of the options for each control.
     * \param customOptionsDefault [out] Deafault options.
     * \return Success if the device implements any custom enumerator control.
     */
    ErrorCodes_t getCustomOptions(std::vector <std::string> &customOptions, std::vector <std::vector <std::string> > &customOptionsDescriptions, std::vector <uint16_t> &customOptionsDefault);

    /*! \brief Get the specifications of the custom controls of type value.
     *
     * \param customDoubles [out] Names of the controls.
     * \param customDoublesRanges [out] Ranges of the values.
     * \param customDoublesDefault [out] Deafault values.
     * \return Success if the device implements any custom value control.
     */
    ErrorCodes_t getCustomDoubles(std::vector <std::string> &customDoubles, std::vector <RangedMeasurement_t> &customDoublesRanges, std::vector <double> &customDoublesDefault);

protected:
    /*! \brief Sets everything the device database (src/devicedb) describes for the device class \p cppClass:
     *  name, channels and boards, clamping modalities with their ranges, filters and defaults, parameter ranges,
     *  sampling rates and every coder. Constructors call it first and keep only what the database does not
     *  describe yet. Throws std::runtime_error if the embedded data is inconsistent.
     */
    void applyDeviceDescription(const std::string &cppClass);

    typedef struct MsgResume {
        uint16_t typeId;
        uint16_t heartbeat;
        uint32_t dataLength;
        uint32_t startDataPtr;
    } MsgResume_t;

    typedef enum LiquidJunctionProcessing {
        LiquidJunctionProcessingWaitCommandApplied,
        LiquidJunctionProcessingTransientsStarted,
        LiquidJunctionProcessingWaitTransients,
        LiquidJunctionProcessingCollectData,
        LiquidJunctionProcessingNum,
    } LiquidJunctionProcessing_t;

    typedef enum OffsetRecalibState {
        OffsetRecalibIdle,
        OffsetRecalibStarting,
        OffsetRecalibFirstStep,
        OffsetRecalibCheck,
        OffsetRecalibSuccess,
        OffsetRecalibFail,
        OffsetRecalibTerminate,
        OffsetRecalibStatesNum
    } OffsetRecalibState_t;

    typedef enum LiquidJunctionState {
        LiquidJunctionIdle,
        LiquidJunctionStarting,
        LiquidJunctionFirstStep,
        LiquidJunctionOnlyPosSat,
        LiquidJunctionOnlyNegSat,
        LiquidJunctionOnlySat,
        LiquidJunctionOnlyOneVal,
        LiquidJunctionSatAndOneVal,
        LiquidJunctionTwoVals,
        LiquidJunctionTerminate,
        LiquidJunctionSuccess,
        LiquidJunctionFailOpenCircuit,
        LiquidJunctionFailTooManySteps,
        LiquidJunctionFailSaturation,
        LiquidJunctionStatesNum
    } LiquidJunctionState_t;

    typedef enum ParsingStatus {
        ParsingNone,
        ParsingPreparing,
        ParsingParsing
    } ParsingStatus_t;

    /*************\
     *  Methods  *
    \*************/

    void createDebugFiles();
    void createDebugFiles(int debugLevel);
    virtual ErrorCodes_t startCommunication(std::string fwPath) = 0;
    virtual ErrorCodes_t initializeMemory();
    virtual void initializeVariables();
    virtual ErrorCodes_t deviceConfiguration();
    virtual void createCommunicationThreads();
    virtual ErrorCodes_t initializeHW() = 0;

    virtual void enableOverheatingCounterMeasures();
    virtual ErrorCodes_t stopCommunication() = 0;
    virtual void deinitializeMemory();
    virtual void deinitializeVariables();

    void closeDebugFiles();
    void closeDebugFiles(int debugLevel);
    virtual void joinCommunicationThreads();

    virtual void initializeCalibration();
    virtual void deinitializeCalibration();
    virtual void initializeLiquidJunction();

    bool checkProtocolValidity(std::string &message);

    void initializeRawDataFilterVariables();
    void deInitializeRawDataFilterVariables();
    void computeRawDataFilterCoefficients();
    double applyRawDataFilter(uint16_t channelIdx, double x, double * iirNum, double * iirDen);
    virtual void computeDataReadPolicy();

    uint32_t getSamplingRateModesNum();
    virtual std::vector <double> user2AsicDomainTransform(int chIdx, std::vector <double> userDomainParams);
    virtual std::vector <double> asic2UserDomainTransform(int chIdx, std::vector <double> asicDomainParams, double oldUCpVc, double oldUCpCc);
    virtual ErrorCodes_t asic2UserDomainCompensable(int chIdx, std::vector <double> asicDomainParams, std::vector <double> userDomainParams);

    void fillBoardList(uint16_t numOfBoards, uint16_t numOfChannelsOnBoard);
    void fillChannelList(uint16_t numOfBoards, uint16_t numOfChannelsOnBoard);

    void flushBoardList();

    virtual void handleCommunicationWithDevice() = 0;
    virtual uint32_t readDataFromDevice() = 0;
    virtual void parseDataFromDevice() = 0;

    void forceOutMessage();
    void updateVoltageHoldTuner(bool applyFlag);
    void updateCurrentHoldTuner(bool applyFlag);
    ErrorCodes_t resetProtocol();

    void stackOutgoingMessage(CommandStatus * txDataMessage, CommandOptions_t commandOptions = CommandOptions_t());

    ErrorCodes_t updateLiquidJunctionVoltage(uint16_t channelIdx, bool applyFlag);
    virtual void processTemperatureData(std::vector <Measurement_t> temperaturesRead);
    void updateLjState(int channelIdx);
    void updateLjVoltage(int channelIdx, int gain, std::vector <uint16_t> &channelIndexes, std::vector <Measurement_t> &voltages);
    bool updateLjRes(int channelIdx);
    bool updateLjSatRes(int channelIdx, bool posCurr);

    ErrorCodes_t resetCalibRShuntConductance(std::vector <uint16_t> channelIndexes, bool applyFlag);
    void processLiquidJunctionData(RxMessage msg);
    bool computeOffetCorrection();
    bool computeLiquidJunction();
    void processTemperatureData(RxMessage msg);
    uint16_t popUint16FromRxRawBuffer();
    uint32_t popUint32FromRxRawBuffer();
    uint16_t readUint16FromRxRawBuffer(uint32_t n);
    uint32_t readUint32FromRxRawBuffer(uint32_t n);

    /************\
     *  Fields  *
    \************/

    std::string upgradeNotes = "";
    std::string notificationTag = "UNDEFINED";

    uint16_t voltageChannelsNum = 1;
    uint16_t currentChannelsNum = 1;
    uint16_t gpChannelsNum = 0;
    uint16_t totalChannelsNum = voltageChannelsNum+currentChannelsNum+gpChannelsNum;
    uint16_t stimulusBlockSize = 1;

    ChannelSources_t availableVoltageSourcesIdxs;
    ChannelSources_t availableCurrentSourcesIdxs;

    uint16_t totalBoardsNum = 1;
    uint16_t channelsPerBoard = 1;

    uint16_t temperatureChannelsNum = 0;
    std::vector <std::string> temperatureChannelsNames;
    std::vector <RangedMeasurement_t> temperatureChannelsRanges;

    FrameManager * frameManager = nullptr;

    unsigned int packetsPerFrame = 1;

    uint32_t rxSyncWord = 0x5aa55aa5;
    uint32_t rxSyncWordSize = sizeof(rxSyncWord);

    int motherboardBootTime_s = 1;
    int fwSize_B = 1000;

    /*! Read data buffer management */
    uint16_t rxMaxWords;
    uint32_t maxInputDataLoadSize;
    uint8_t * rxRawBuffer = nullptr; /*!< Raw incoming data from the device */
    uint16_t * rxRawBuffer16 = nullptr; /*!< Raw incoming data from the device */
    uint32_t rxRawBufferReadOffset = 0; /*!< Device Rx buffer offset position in which data are collected by the outputDataBuffer */
    uint32_t rxRawBufferReadLength = 0; /*!< Length of the part of the buffer to be processed */
    bool rxRawBufferEmpty = false; /*!< Debug variable to stop parsing read data pretend that the rawBuffer has always room to write in */
    bool rxRawBufferFull = false; /*!< Debug variable to stop data reading from the device and pretend that the rawBuffer is always full of data to process */
    uint32_t maxRxRawBytesRead = 0;
    uint32_t rxRawBytesAvailable = 0;
    uint32_t rxRawBufferWriteOffset = 0; /*!< Device Rx buffer offset position in which data are written by FTDI device */
    uint32_t rxRawBufferMask;
    uint32_t rxPrevMsgBufferWriteOffset = 0;

    /*! Write data buffer management */
    std::vector <uint16_t> * txMsgBuffer = nullptr; /*!< Buffer of arrays of bytes to communicate to the device */
    std::vector <std::vector <uint16_t>> txMsgToBeSentWords; /*!< Buffer of list of words in txMsgBuffer */
    std::vector <CommandOptions_t> txMsgOption; /*!< Buffer of commandOptions */
    uint32_t txMsgBufferWriteOffset = 0; /*!< Offset of the part of buffer to be written */
    uint32_t txMsgBufferReadLength = 0; /*!< Length of the part of the buffer to be processed */
    uint16_t txDataWords;
    uint16_t txMaxWords;
    uint16_t txMaxRegs;
    std::unique_ptr <CommandStatus> txStatusOwner; /*!< Status of the words written, owned by the dispatcher */
    CommandStatus * const txStatus; /*!< Non-owning alias of txStatusOwner, the pointer the coders encode into */

    std::vector <uint16_t> rxWordOffsets;
    std::vector <uint16_t> rxWordLengths;
    uint16_t rxCurrentBlockLength = 1; /*! current data comes in blocks. If rxCurrentBlockLength = 4, then 4 samples for a given channel are obtained before moving to data from the following channel */

    bool onTimeHwFlag = false;
    RangedMeasurement_t onTimeRange = {0.0, (std::numeric_limits <double> ::max)(), 1.0, UnitPfxNone, "s"};

    bool canDoEpisodic = false;
    bool properHeaderPackets = false;

    bool resetStateFlag = false;

    /*! State array params */
    unsigned int stateMaxNum;
    unsigned int stateWordOffset;
    unsigned int stateWordsNum;
    RangedMeasurement_t stateArrayReactionTimeRange = {0.0, 1.0, 1.0, UnitPfxNone, "s"};

    /*! Protocol's parameters */
    unsigned int protocolMaxItemsNum = 0;
    unsigned int protocolWordOffset;
    unsigned int protocolItemsWordsNum;
    double protocolFpgaClockFrequencyHz = 10.0e6;

    bool voltageProtocolStepImplemented = false;
    bool voltageProtocolRampImplemented = false;
    bool voltageProtocolSinImplemented = false;

    bool currentProtocolStepImplemented = false;
    bool currentProtocolRampImplemented = false;
    bool currentProtocolSinImplemented = false;

    RangedMeasurement_t protocolTimeRange;
    RangedMeasurement_t positiveProtocolTimeRange;
    RangedMeasurement_t protocolFrequencyRange;
    RangedMeasurement_t positiveProtocolFrequencyRange;

    uint16_t selectedProtocolItemsNum = 0;
    uint16_t selectedProtocolId = 0;
    Measurement_t selectedProtocolVrest = {0.0, UnitPfxNone, "V"};
    Measurement_t selectedProtocolIrest = {0.0, UnitPfxNone, "A"};

    RangedMeasurement_t zapDurationRange = {0.0, 0.0, 1.0, UnitPfxNone, "s"};

    uint32_t clampingModalitiesNum = 0;
    uint32_t selectedClampingModalityIdx = 0;
    bool clampingModalitySetFlag = false;
    uint32_t selectedClampingModality = UNDEFINED_CLAMP;
    uint32_t previousClampingModality = UNDEFINED_CLAMP;
    std::vector <ClampingModality_t> clampingModalitiesArray;
    uint16_t defaultClampingModalityIdx = 0;

    bool independentVcCurrentRanges = false;
    bool independentCcVoltageRanges = false;

    uint32_t vcCurrentRangesNum = 0;
    std::vector <uint16_t> selectedVcCurrentRangeIdx;
    std::vector <uint16_t> storedVcCurrentRangeIdx;
    std::vector <RangedMeasurement_t> vcCurrentRangesArray;
    std::vector <uint16_t> defaultVcCurrentRangeIdxs;

    uint32_t vcVoltageRangesNum = 0;
    uint32_t selectedVcVoltageRangeIdx = 0;
    std::vector <RangedMeasurement_t> vcVoltageRangesArray;
    uint16_t defaultVcVoltageRangeIdx = 0;

    uint32_t liquidJunctionRangesNum = 0;
    uint32_t selectedLiquidJunctionRangeIdx = 0;
    std::vector <RangedMeasurement_t> liquidJunctionRangesArray;
    uint16_t defaultLiquidJunctionRangeIdx = 0;

    uint32_t ccCurrentRangesNum = 0;
    uint32_t selectedCcCurrentRangeIdx = 0;
    std::vector <RangedMeasurement_t> ccCurrentRangesArray;
    uint16_t defaultCcCurrentRangeIdx = 0;

    uint32_t ccVoltageRangesNum = 0;
    std::vector <uint16_t> selectedCcVoltageRangeIdx;
    std::vector <RangedMeasurement_t> ccVoltageRangesArray;
    uint16_t defaultCcVoltageRangeIdx = 0;

    uint32_t gpRangesNum = 0;
    std::vector <uint16_t> selectedGpRangeIdx;
    std::vector <RangedMeasurement_t> gpRangesArray;
    uint16_t defaultGpRangeIdx = 0;

    uint32_t vcCurrentFiltersNum = 0;
    uint32_t selectedVcCurrentFilterIdx = 0;
    std::vector <Measurement_t> vcCurrentFiltersArray;
    uint16_t defaultVcCurrentFilterIdx = 0;

    uint32_t vcVoltageFiltersNum = 0;
    uint32_t selectedVcVoltageFilterIdx = 0;
    std::vector <Measurement_t> vcVoltageFiltersArray;
    uint16_t defaultVcVoltageFilterIdx = 0;

    uint32_t ccCurrentFiltersNum = 0;
    uint32_t selectedCcCurrentFilterIdx = 0;
    std::vector <Measurement_t> ccCurrentFiltersArray;
    uint16_t defaultCcCurrentFilterIdx = 0;

    uint32_t ccVoltageFiltersNum = 0;
    uint32_t selectedCcVoltageFilterIdx = 0;
    std::vector <Measurement_t> ccVoltageFiltersArray;
    uint16_t defaultCcVoltageFilterIdx = 0;

    uint32_t samplingRatesNum;
    std::unordered_map <uint32_t, uint32_t> sr2srm; /*! sampling rate to sampling rate mode mapping */
    std::vector <Measurement_t> realSamplingRatesArray;
    std::vector <Measurement_t> integrationStepArray;
    unsigned int defaultSamplingRateIdx = 0;
    std::unordered_map <uint16_t, uint16_t> sr2LpfVcCurrentMap;
    std::unordered_map <uint16_t, uint16_t> sr2LpfCcVoltageMap;

    uint32_t clockDividersNum;
    std::vector <uint32_t> clockDividersArray;

    std::vector <Measurement_t> selectedVoltageHoldVector; /*! \todo FCON sostituibile con le info reperibili dai channel model? */
    std::vector <Measurement_t> selectedCurrentHoldVector; /*! \todo FCON sostituibile con le info reperibili dai channel model? */
    std::vector <Measurement_t> selectedVoltageHalfVector; /*! \todo FCON sostituibile con le info reperibili dai channel model? */
    std::vector <Measurement_t> selectedCurrentHalfVector; /*! \todo FCON sostituibile con le info reperibili dai channel model? */

    Measurement_t defaultVoltageHoldTuner = {0.0, UnitPfxNone, "V"};
    Measurement_t defaultCurrentHoldTuner = {0.0, UnitPfxNone, "A"};
    Measurement_t defaultVoltageHalfTuner = {0.0, UnitPfxNone, "V"};
    Measurement_t defaultCurrentHalfTuner = {0.0, UnitPfxNone, "A"};

    Measurement_t defaultVInitRampTuner = {0.0, UnitPfxNone, "V"};
    Measurement_t defaultVFinalRampTuner = {0.0, UnitPfxNone, "V"};
    Measurement_t defaultTRampTuner = {0.0, UnitPfxNone, "s"};

    std::vector <Measurement_t> selectedLiquidJunctionVector; /*! \todo FCON sostituibile con le info reperibili dai channel model? */
    std::vector <int16_t> ccLiquidJunctionVector;
    std::vector <int16_t> ccLiquidJunctionVectorApplied;
    bool subtractLiquidJunctionFromCcFlag = false;

    RangedMeasurement_t gateVoltageRange;
    std::vector <Measurement_t> selectedGateVoltageVector;

    RangedMeasurement_t sourceVoltageRange;
    std::vector <Measurement_t> selectedSourceVoltageVector;
    uint16_t selectedSourceForVoltageChannelIdx;
    uint16_t selectedSourceForCurrentChannelIdx;

    /*! Calibration  */
    CalibrationParams_t calibrationParams;
    CalibrationParams_t originalCalibrationParams;
    std::vector <RangedMeasurement_t> rRShuntConductanceCalibRange;

    // Calibration DAC ranges
    RangedMeasurement_t calibCcCurrentGainRange;
    std::vector <RangedMeasurement_t> calibCcCurrentOffsetRanges;

    RangedMeasurement_t calibVcVoltageGainRange;
    std::vector <RangedMeasurement_t> calibVcVoltageOffsetRanges;

    // Calibration ADC ranges
    RangedMeasurement_t calibVcCurrentGainRange;
    std::vector <RangedMeasurement_t> calibVcCurrentOffsetRanges;

    RangedMeasurement_t calibCcVoltageGainRange;
    std::vector <RangedMeasurement_t> calibCcVoltageOffsetRanges;

    ErrorCodes_t calibrationLoadingError = ErrorCalibrationNotLoadedYet;
    std::vector <std::string> calibrationFileNames = {""};
    std::vector <std::vector <bool>> calibrationFilesOkFlags = {{false}};
    std::string calibrationMappingFileDir = "";
    std::string calibrationMappingFilePath = "";

    bool calibrationFileRequired = false;

    /*! Compensation options  */
    std::vector <uint16_t> selectedRsCorrBws;
    std::vector <Measurement_t> rsCorrBwArray;
    uint16_t defaultRsCorrBwIdx;

    /*! Features in ASIC domain, depend on asic*/
    std::vector <RangedMeasurement> pipetteCapacitanceRange;
    std::vector <RangedMeasurement> ccPipetteCapacitanceRange;
    std::vector <RangedMeasurement> membraneCapValueRange;
    std::vector <RangedMeasurement> membraneCapTauValueRange;
    RangedMeasurement_t rsCorrValueRange;
    RangedMeasurement_t rsPredGainRange;
    RangedMeasurement_t rsPredTauRange;

    std::vector <CompensationControl_t> compensationControls[CompensationUserParamsNum];

    /*! Default parameter values in USER domain */
    std::vector <double> defaultUserDomainParams;

    std::vector <double> membraneCapValueInjCapacitance;
    std::vector <std::vector <std::string> > compensationOptionStrings;

    std::vector <std::vector <double> > compValueMatrix;
    std::vector <bool> compensationsEnableFlags[CompensationTypesNum];
    bool vcCompensationsActivated = false;
    bool ccCompensationsActivated = false;

    bool anyOffsetRecalibrationActive = false;
    bool anyLiquidJunctionActive = false;
    bool computeCurrentOffsetFlag = false;

    std::vector <OffsetRecalibStatus_t> offsetRecalibStatuses;
    std::vector <OffsetRecalibState_t> offsetRecalibStates;

    std::string deviceId = "";
    std::string deviceName = "undefined";

    bool threadsStarted = false;
    bool stopConnectionFlag = false;
    bool calibrationModeFlag = false;
    ParsingStatus_t parsingStatus = ParsingNone;

    std::vector <BoardModel *> boardModels;
    std::vector <ChannelModel *> channelModels;

    int16_t selectedSamplingRateIdx = -1;
    int16_t selectedClockDividerIdx = -1;

    std::vector <double> currentResolutions;
    std::vector <double> voltageResolutions;
    std::vector <double> gpResolutions;
    double liquidJunctionResolution = 1.0;
    bool liquidJunctionSameRangeAsVcDac = true;

    std::vector <RangedMeasurement_t> voltageRanges;
    std::vector <RangedMeasurement_t> currentRanges;
    std::vector <RangedMeasurement_t> gpRanges;
    RangedMeasurement_t liquidJunctionRange;

    Measurement_t samplingRate = {200.0, UnitPfxKilo, "Hz"};
    Measurement_t integrationStep = {5.0, UnitPfxMicro, "s"};
    Measurement_t stateArrayReactionTime = {0.0, UnitPfxMicro, "s"};

    std::vector <uint16_t> allChannelIndexes;

    int digitalOutputsNum = 0;

    uint16_t customFlagsNum = 0;
    std::vector <std::string> customFlagsNames;
    std::vector <bool> customFlagsDefault;

    uint16_t customOptionsNum = 0;
    std::vector <std::string> customOptionsNames;
    std::vector <std::vector <std::string> > customOptionsDescriptions;
    std::vector <uint16_t> customOptionsDefault;

    uint16_t customDoublesNum = 0;
    std::vector <std::string> customDoublesNames;
    std::vector <RangedMeasurement_t> customDoublesRanges;
    std::vector <double> customDoublesDefault;

    std::vector <LiquidJunctionStatus_t> liquidJunctionStatuses;

    /*******************************\
     * offset correction variables *
    \*******************************/

    std::vector <double> offsetRecalibrationReadouts;
    std::vector <double> offsetRecalibrationReadCount;
    std::vector <LiquidJunctionState_t> liquidJunctionStates;
    std::vector <int64_t> liquidJunctionCurrentSums;
    std::vector <double> liquidJunctionCurrentEstimates;
    std::vector <double> liquidJunctionResistanceEstimates;
    std::vector <double> liquidJunctionMinPosSatVoltage;
    std::vector <double> liquidJunctionMaxNegSatVoltage;
    std::vector <double> liquidJunctionSatResistanceEstimates;
    int64_t liquidJunctionCurrentEstimatesNum;
    std::vector <Measurement_t> liquidJunctionVoltagesBackup;
    std::vector <double> liquidJunctionDeltaVoltages;
    std::vector <double> liquidJunctionDeltaCurrents;
    std::vector <double> liquidJunctionSmallestCurrentChange;
    std::vector <uint16_t> liquidJunctionConvergingCount;
    std::vector <uint16_t> liquidJunctionConvergedCount;
    std::vector <uint16_t> liquidJunctionSaturationCount;
    std::vector <uint16_t> liquidJunctionOpenCircuitCount;
    std::vector <int64_t> ljResN;
    std::vector <double> ljResSx2;
    std::vector <double> ljResSx;
    std::vector <double> ljResSy;
    std::vector <double> ljResSxy;
    // std::vector <double> ljMaxRes;
    std::vector <double> ljTargetCurrents;
    bool targetCurrentEnabled = false;

    double minLiquidJunctionEstimationTimeS = 0.25;
    double minLiquidJunctionTransientTimeS = 0.25;

    /***********************\
     *  Filters variables  *
    \***********************/

    Measurement_t rawDataFilterCutoffFrequency = {1.0, UnitPfxTera, "Hz"};
    bool rawDataFilterLowPassFlag = true;
    bool rawDataFilterActiveFlag = false;
    bool rawDataFilterVoltageFlag = false;
    bool rawDataFilterCurrentFlag = false;

    uint32_t maxDownSamplingRatio = 1000;
    uint32_t selectedDownsamplingRatio = 1;
    bool downsamplingFlag = false;
    uint32_t downsamplingOffset = 0;
    Measurement_t rawDataFilterCutoffFrequencyOverride = {1.0, UnitPfxTera, "Hz"};
    bool rawDataFilterLowPassFlagOverride = false;

    double iirVNum[IIR_ORD+1];
    double iirVDen[IIR_ORD+1];
    double iirINum[IIR_ORD+1];
    double iirIDen[IIR_ORD+1];

    double ** iirX = nullptr;
    double ** iirY = nullptr;

    uint16_t iirOff = 0;

    /************\
     *  Coders  *
    \************/

    std::vector <CommandCoder *> coders;

    BoolCoder * asicResetCoder = nullptr;
    BoolCoder * fpgaResetCoder = nullptr;
    BoolCoder * overHeatingModeCoder = nullptr;

    BoolCoder * clampingModeCoder = nullptr;
    std::vector <BoolCoder *> vcCurrentRangeCoders;
    std::vector <BoolCoder *> vcVoltageRangeCoders;
    std::vector <BoolCoder *> ccCurrentRangeCoders;
    std::vector <BoolCoder *> ccVoltageRangeCoders;
    BoolCoder * vcCurrentFilterCoder = nullptr;
    BoolCoder * vcVoltageFilterCoder = nullptr;
    BoolCoder * ccCurrentFilterCoder = nullptr;
    BoolCoder * ccVoltageFilterCoder = nullptr;

    std::vector <BoolCoder *> enableStimulusCoders;
    std::vector <BoolCoder *> turnChannelsOnCoders;
    BoolCoder * samplingRateCoder = nullptr;
    BoolCoder * clockDividerCoder = nullptr;

    std::vector <std::vector <DoubleCoder *> > vHoldTunerCoders;
    std::vector <std::vector <DoubleCoder *> > vHalfTunerCoders;
    std::vector <std::vector <DoubleCoder *> > cHoldTunerCoders;
    std::vector <std::vector <DoubleCoder *> > cHalfTunerCoders;

    std::vector <std::vector <DoubleCoder *> > vInitRampTunerCoders;
    std::vector <std::vector <DoubleCoder *> > vFinalRampTunerCoders;
    std::vector <DoubleCoder *> tRampTunerCoders;
    std::vector <std::vector <DoubleCoder *> >  quotRampTunerCoders;
    std::vector <std::vector <DoubleCoder *> > remRampTunerCoders;
    std::vector <BoolCoder *> activateRampTunerCoders;

    std::vector <std::vector <DoubleCoder *> > liquidJunctionVoltageCoders;
    std::vector <std::vector <DoubleCoder *> > currentTrackingCoders;
    std::vector <DoubleCoder *> calibCcCurrentGainCoders;
    std::vector <std::vector <DoubleCoder *> > calibCcCurrentOffsetCoders;
    std::vector <DoubleCoder *> calibVcVoltageGainCoders;
    std::vector <std::vector <DoubleCoder *> > calibVcVoltageOffsetCoders;
    std::vector <DoubleCoder *> calibVcCurrentGainCoders;
    std::vector <std::vector <DoubleCoder *> > calibVcCurrentOffsetCoders;
    std::vector <DoubleCoder *> calibCcVoltageGainCoders;
    std::vector <std::vector <DoubleCoder *> > calibCcVoltageOffsetCoders;
    std::vector <std::vector <DoubleCoder *> > calibRShuntConductanceCoders;
    std::vector <std::vector <DoubleCoder *> > calibRsCorrOffsetDacCoders;
    std::vector <DoubleCoder *> gateVoltageCoders;
    std::vector <DoubleCoder *> sourceVoltageCoders;

    std::vector <BoolCoder *> calSwCoders;
    std::vector <BoolCoder *> vcSwCoders;
    std::vector <BoolCoder *> ccSwCoders;
    std::vector <BoolCoder *> vcCcSelCoders;
    std::vector <BoolCoder *> ccStimEnCoders;
    BoolArrayCoder* sourceForVoltageChannelCoder = nullptr;
    BoolArrayCoder* sourceForCurrentChannelCoder = nullptr;

    BoolCoder * numberOfStatesCoder = nullptr;
    BoolCoder * initialStateCoder = nullptr;
    DoubleCoder * stateArrayMovingAverageLengthCoder = nullptr;
    std::vector <BoolCoder *> enableStateArrayChannelsCoder;

    std::vector <std::vector <DoubleCoder *> > stateAppliedVoltageCoders;

    std::vector <BoolArrayCoder *> stateTimeoutFlagCoders;
    std::vector <BoolArrayCoder *> stateTriggerFlagCoders;
    std::vector <BoolArrayCoder *> stateTriggerDeltaFlagCoders;
    std::vector <DoubleCoder *> stateTimeoutValueCoders;
    std::vector <BoolCoder *> stateTimeoutNextStateCoders;
    std::vector <std::vector <DoubleCoder *> > stateMinTriggerCurrentCoders;
    std::vector <std::vector <DoubleCoder *> > stateMaxTriggerCurrentCoders;
    std::vector <BoolCoder *> stateTriggerNextStateCoders;

    std::vector <BoolArrayCoder *> zapCoders;
    DoubleCoder * zapDurationCoder = nullptr;

    DoubleCoder * stimRestCoder = nullptr;

    BoolArrayCoder * bitDebugCoder = nullptr;
    BoolArrayCoder * wordDebugCoder = nullptr;

    /*! Protocol coders */
    bool protocolResetFlag = true;
    BoolArrayCoder * protocolResetCoder = nullptr;
    BoolArrayCoder * protocolIdCoder = nullptr;
    BoolArrayCoder * protocolItemsNumberCoder = nullptr;
    BoolArrayCoder * protocolSweepsNumberCoder = nullptr;
    std::vector <DoubleCoder *> voltageProtocolRestCoders;
    std::vector <DoubleCoder *> currentProtocolRestCoders;

    std::vector <std::vector <DoubleCoder *> > voltageProtocolStim0Coders;
    std::vector <std::vector <DoubleCoder *> > voltageProtocolStim0StepCoders;
    std::vector <std::vector <DoubleCoder *> > voltageProtocolStim1Coders;
    std::vector <std::vector <DoubleCoder *> > voltageProtocolStim1StepCoders;

    std::vector <std::vector <DoubleCoder *> > currentProtocolStim0Coders;
    std::vector <std::vector <DoubleCoder *> > currentProtocolStim0StepCoders;
    std::vector <std::vector <DoubleCoder *> > currentProtocolStim1Coders;
    std::vector <std::vector <DoubleCoder *> > currentProtocolStim1StepCoders;

    std::vector <DoubleCoder *> protocolTime0Coders;
    std::vector <DoubleCoder *> protocolTime0StepCoders;
    std::vector <DoubleCoder *> protocolFrequency0Coders;
    std::vector <DoubleCoder *> protocolFrequency0StepCoders;

    std::vector <BoolArrayCoder *> protocolItemIdxCoders;
    std::vector <BoolArrayCoder *> protocolNextItemIdxCoders;
    std::vector <BoolArrayCoder *> protocolLoopRepetitionsCoders;

    std::vector <BoolArrayCoder *> protocolApplyStepsCoders;
    std::vector <BoolArrayCoder *> protocolStimHalfCoders;
    std::vector <BoolArrayCoder *> protocolItemTypeCoders;
    std::vector <BoolArrayCoder *> protocolItemDigitalOutCoders;

    std::vector <BoolCoder *> liquidJunctionCompensationCoders;
    std::vector <BoolCoder *> liquidJunctionAutoStopCoders;
    std::vector <BoolCoder *> liquidJunctionResetCoders;

    /*! Compensations coders (all in asic domain) */
    std::vector <BoolCoder*> pipetteCapEnCompensationCoders;
    std::vector <MultiCoder*> pipetteCapValCompensationMultiCoders;
    std::vector <BoolCoder*> membraneCapEnCompensationCoders;
    std::vector <MultiCoder*> membraneCapValCompensationMultiCoders;
    std::vector <MultiCoder*> membraneCapTauValCompensationMultiCoders; // includes Tau Values and Tau Ranges
    std::vector <BoolCoder*>  rsCorrEnCompensationCoders;
    std::vector <DoubleCoder*>  rsCorrValCompensationCoders;
    std::vector <BoolArrayCoder*>  rsCorrBwCompensationCoders;
    std::vector <BoolCoder*>  rsPredEnCompensationCoders;
    std::vector <DoubleCoder*> rsPredGainCompensationCoders;
    std::vector <DoubleCoder*> rsPredTauCompensationCoders;
    std::vector <BoolCoder*> pipetteCapCcEnCompensationCoders;
    std::vector <MultiCoder*> pipetteCapCcValCompensationMultiCoders;

    BoolCoder * spiCommandCoder = nullptr;
    BoolCoder * spiDataLoadCoder = nullptr;

    std::vector <BoolArrayCoder *> customFlagsCoders;
    std::vector <BoolArrayCoder *> customOptionsCoders;
    std::vector <DoubleCoder *> customDoublesCoders;

    /********************************************\
     *  Multi-thread synchronization variables  *
    \********************************************/

    mutable std::mutex rxRawMutex;
    std::condition_variable rxRawBufferNotEmpty;
    std::condition_variable rxRawBufferNotFull;

    mutable std::mutex txMutex;
    std::condition_variable txMsgBufferNotEmpty;
    std::condition_variable txMsgBufferNotFull;

    mutable std::mutex ljMutex;
    bool liquidJunctionControlPending = false;
    LiquidJunctionProcessing_t liquidJunctionProcessing = LiquidJunctionProcessingWaitCommandApplied;

    std::thread deviceCommunicationThread;
    std::thread rxConsumerThread;
    std::thread liquidJunctionThread;

    std::chrono::steady_clock::time_point startPrintfTime;
    std::chrono::steady_clock::time_point currentPrintfTime;

    FILE * txFid = nullptr;
    FILE * rxRawFid = nullptr;
    FILE * rxFid = nullptr;
    FILE * ljFid = nullptr;
    FILE * tempFid = nullptr;
};

#endif // MESSAGEDISPATCHER_H

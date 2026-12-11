/*! Test stub of the FTDI libMPSSE SPI API (declarations only: ftdi_utils loads it at runtime) */
#ifndef LIBMPSSE_SPI_STUB_H
#define LIBMPSSE_SPI_STUB_H
#include <cstdint>
#include "ftd2xx.h"

typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;

#define SPI_CONFIG_OPTION_MODE0 0x00000000
#define SPI_CONFIG_OPTION_CS_DBUS3 0x00000000
#define SPI_CONFIG_OPTION_CS_DBUS4 0x00000004
#define SPI_CONFIG_OPTION_CS_DBUS5 0x00000008
#define SPI_CONFIG_OPTION_CS_ACTIVELOW 0x00000020
#define SPI_TRANSFER_OPTIONS_SIZE_IN_BYTES 0x00000000
#define SPI_TRANSFER_OPTIONS_SIZE_IN_BITS 0x00000001
#define SPI_TRANSFER_OPTIONS_CHIPSELECT_ENABLE 0x00000002
#define SPI_TRANSFER_OPTIONS_CHIPSELECT_DISABLE 0x00000004

typedef struct ChannelConfig_t {
    uint32 ClockRate;
    uint8 LatencyTimer;
    uint32 configOptions;
    uint32 Pin;
    uint16 reserved;
} ChannelConfig;

extern "C" {
void Init_libMPSSE(void);
void Cleanup_libMPSSE(void);
FT_STATUS SPI_GetNumChannels(uint32 *numChannels);
FT_STATUS SPI_GetChannelInfo(uint32 index, FT_DEVICE_LIST_INFO_NODE *chanInfo);
FT_STATUS SPI_OpenChannel(uint32 index, FT_HANDLE *handle);
FT_STATUS SPI_InitChannel(FT_HANDLE handle, ChannelConfig *config);
FT_STATUS SPI_CloseChannel(FT_HANDLE handle);
FT_STATUS SPI_Read(FT_HANDLE handle, uint8 *buffer, uint32 sizeToTransfer, uint32 *sizeTransfered, uint32 options);
FT_STATUS SPI_Write(FT_HANDLE handle, uint8 *buffer, uint32 sizeToTransfer, uint32 *sizeTransfered, uint32 options);
FT_STATUS FT_WriteGPIO(FT_HANDLE handle, uint8 dir, uint8 value);
FT_STATUS FT_ReadGPIO(FT_HANDLE handle, uint8 *value);
}
#endif

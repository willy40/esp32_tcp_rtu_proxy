#pragma once

#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C"
{
#endif

// Modbus RTU specific definitions
#define MODBUS_RTU_MIN_FRAME_SIZE 4   // SID + Function + CRC (minimum)
#define MODBUS_RTU_MAX_FRAME_SIZE 256 // Standard Modbus RTU max
#define MODBUS_CRC_SIZE 2             // CRC16 size in bytes

// Modbus function codes
#define MODBUS_FC_READ_COILS 0x01
#define MODBUS_FC_READ_DISCRETE_INPUTS 0x02
#define MODBUS_FC_READ_HOLDING_REGS 0x03
#define MODBUS_FC_READ_INPUT_REGS 0x04
#define MODBUS_FC_WRITE_SINGLE_COIL 0x05
#define MODBUS_FC_WRITE_SINGLE_REG 0x06
#define MODBUS_FC_WRITE_MULTIPLE_COILS 0x0F
#define MODBUS_FC_WRITE_MULTIPLE_REGS 0x10

// Modbus exception codes
#define MODBUS_EXCEPTION_ILLEGAL_FUNCTION 0x01
#define MODBUS_EXCEPTION_ILLEGAL_DATA_ADDRESS 0x02
#define MODBUS_EXCEPTION_ILLEGAL_DATA_VALUE 0x03
#define MODBUS_EXCEPTION_SLAVE_DEVICE_FAILURE 0x04
#define MODBUS_EXCEPTION_ACKNOWLEDGE 0x05
#define MODBUS_EXCEPTION_SLAVE_DEVICE_BUSY 0x06
#define MODBUS_EXCEPTION_GATEWAY_PATH_UNAVAIL 0x0A
#define MODBUS_EXCEPTION_GATEWAY_TARGET_FAILED 0x0B

#define MAX_DATA_LENGTH 256
#define MBAP_SIZE 6 // TID (2) + PID (2) + Length (2)

// Struktura ramki protokołu
#pragma pack(push, 1)
    typedef struct
    {
        uint16_t tid;                      // Transaction ID (2 bytes)
        uint16_t length;                   // ADU Length (2 bytes)
        uint8_t adu_data[MAX_DATA_LENGTH]; // Modbus ADU data
    } protocol_frame_t;
#pragma pack(pop)

    uint16_t modbus_calculate_crc16(const uint8_t *data, size_t length);
    size_t modbus_tcp_to_rtu(const protocol_frame_t *tcp_frame, uint8_t *rtu_buffer, size_t buffer_size);
    esp_err_t modbus_rtu_to_tcp(const uint8_t *rtu_buffer, size_t rtu_length,
                                protocol_frame_t *tcp_frame, uint16_t original_tid);
    bool modbus_validate_rtu_crc(const uint8_t *rtu_buffer, size_t length);
    esp_err_t modbus_create_error_response(const protocol_frame_t *original_frame,
                                           uint8_t exception_code,
                                           protocol_frame_t *error_frame);

    static inline bool modbus_is_error_response(uint8_t function_code)
    {
        return (function_code & 0x80) != 0;
    }

    static inline uint8_t modbus_get_original_function(uint8_t error_function_code)
    {
        return error_function_code & 0x7F;
    }

#ifdef __cplusplus
}
#endif
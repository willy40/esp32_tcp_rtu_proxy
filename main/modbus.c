// Standard C libraries
#include <string.h>

// ESP-IDF Core
#include "esp_log.h"

// Project modules
#include "modbus.h"
#include "tcp_server.h"

// Constants and definitions
static const char *TAG = "modbus";

#define ADU_FCODE_INDEX 1

// Modbus CRC16 lookup table (pre-calculated for performance)
static const uint16_t crc16_table[256] = {
    0x0000, 0xC0C1, 0xC181, 0x0140, 0xC301, 0x03C0, 0x0280, 0xC241,
    0xC601, 0x06C0, 0x0780, 0xC741, 0x0500, 0xC5C1, 0xC481, 0x0440,
    0xCC01, 0x0CC0, 0x0D80, 0xCD41, 0x0F00, 0xCFC1, 0xCE81, 0x0E40,
    0x0A00, 0xCAC1, 0xCB81, 0x0B40, 0xC901, 0x09C0, 0x0880, 0xC841,
    0xD801, 0x18C0, 0x1980, 0xD941, 0x1B00, 0xDBC1, 0xDA81, 0x1A40,
    0x1E00, 0xDEC1, 0xDF81, 0x1F40, 0xDD01, 0x1DC0, 0x1C80, 0xDC41,
    0x1400, 0xD4C1, 0xD581, 0x1540, 0xD701, 0x17C0, 0x1680, 0xD641,
    0xD201, 0x12C0, 0x1380, 0xD341, 0x1100, 0xD1C1, 0xD081, 0x1040,
    0xF001, 0x30C0, 0x3180, 0xF141, 0x3300, 0xF3C1, 0xF281, 0x3240,
    0x3600, 0xF6C1, 0xF781, 0x3740, 0xF501, 0x35C0, 0x3480, 0xF441,
    0x3C00, 0xFCC1, 0xFD81, 0x3D40, 0xFF01, 0x3FC0, 0x3E80, 0xFE41,
    0xFA01, 0x3AC0, 0x3B80, 0xFB41, 0x3900, 0xF9C1, 0xF881, 0x3840,
    0x2800, 0xE8C1, 0xE981, 0x2940, 0xEB01, 0x2BC0, 0x2A80, 0xEA41,
    0xEE01, 0x2EC0, 0x2F80, 0xEF41, 0x2D00, 0xEDC1, 0xEC81, 0x2C40,
    0xE401, 0x24C0, 0x2580, 0xE541, 0x2700, 0xE7C1, 0xE681, 0x2640,
    0x2200, 0xE2C1, 0xE381, 0x2340, 0xE101, 0x21C0, 0x2080, 0xE041,
    0xA001, 0x60C0, 0x6180, 0xA141, 0x6300, 0xA3C1, 0xA281, 0x6240,
    0x6600, 0xA6C1, 0xA781, 0x6740, 0xA501, 0x65C0, 0x6480, 0xA441,
    0x6C00, 0xACC1, 0xAD81, 0x6D40, 0xAF01, 0x6FC0, 0x6E80, 0xAE41,
    0xAA01, 0x6AC0, 0x6B80, 0xAB41, 0x6900, 0xA9C1, 0xA881, 0x6840,
    0x7800, 0xB8C1, 0xB981, 0x7940, 0xBB01, 0x7BC0, 0x7A80, 0xBA41,
    0xBE01, 0x7EC0, 0x7F80, 0xBF41, 0x7D00, 0xBDC1, 0xBC81, 0x7C40,
    0xB401, 0x74C0, 0x7580, 0xB541, 0x7700, 0xB7C1, 0xB681, 0x7640,
    0x7200, 0xB2C1, 0xB381, 0x7340, 0xB101, 0x71C0, 0x7080, 0xB041,
    0x5000, 0x90C1, 0x9181, 0x5140, 0x9301, 0x53C0, 0x5280, 0x9241,
    0x9601, 0x56C0, 0x5780, 0x9741, 0x5500, 0x95C1, 0x9481, 0x5440,
    0x9C01, 0x5CC0, 0x5D80, 0x9D41, 0x5F00, 0x9FC1, 0x9E81, 0x5E40,
    0x5A00, 0x9AC1, 0x9B81, 0x5B40, 0x9901, 0x59C0, 0x5880, 0x9841,
    0x8801, 0x48C0, 0x4980, 0x8941, 0x4B00, 0x8BC1, 0x8A81, 0x4A40,
    0x4E00, 0x8EC1, 0x8F81, 0x4F40, 0x8D01, 0x4DC0, 0x4C80, 0x8C41,
    0x4400, 0x84C1, 0x8581, 0x4540, 0x8701, 0x47C0, 0x4680, 0x8641,
    0x8201, 0x42C0, 0x4380, 0x8341, 0x4100, 0x81C1, 0x8081, 0x4040};

// ============================================================================
// CRC Calculation Functions
// ============================================================================

uint16_t modbus_calculate_crc16(const uint8_t *data, size_t length)
{
    if (!data || length == 0)
    {
        ESP_LOGE(TAG, "Invalid CRC parameters");
        return 0xFFFF;
    }

    uint16_t crc = 0xFFFF;

    for (size_t i = 0; i < length; i++)
    {
        uint8_t table_index = (crc ^ data[i]) & 0xFF;
        crc = (crc >> 8) ^ crc16_table[table_index];
    }

    return crc;
}

bool modbus_validate_rtu_crc(const uint8_t *rtu_buffer, size_t length)
{
    if (!rtu_buffer || length < MODBUS_RTU_MIN_FRAME_SIZE)
    {
        ESP_LOGE(TAG, "Invalid CRC validation parameters");
        return false;
    }

    // Extract CRC from frame (last 2 bytes, little-endian)
    uint16_t received_crc = rtu_buffer[length - 2] | (rtu_buffer[length - 1] << 8);

    // Calculate CRC for frame without CRC bytes
    uint16_t calculated_crc = modbus_calculate_crc16(rtu_buffer, length - MODBUS_CRC_SIZE);

    bool valid = (received_crc == calculated_crc);

    if (!valid)
    {
        ESP_LOGW(TAG, "RTU CRC mismatch: received=0x%04X, calculated=0x%04X",
                 received_crc, calculated_crc);
        ESP_LOG_BUFFER_HEX_LEVEL(TAG, rtu_buffer, length, ESP_LOG_DEBUG);
    }

    return valid;
}

// ============================================================================
// Frame Conversion Functions
// ============================================================================

size_t modbus_tcp_to_rtu(const protocol_frame_t *tcp_frame, uint8_t *rtu_buffer, size_t buffer_size)
{
    // Validate input parameters
    if (!tcp_frame || !rtu_buffer)
    {
        ESP_LOGE(TAG, "NULL pointer in TCP to RTU conversion");
        return 0;
    }

    if (buffer_size < MODBUS_RTU_MIN_FRAME_SIZE)
    {
        ESP_LOGE(TAG, "RTU buffer too small: %zu bytes, minimum %d required",
                 buffer_size, MODBUS_RTU_MIN_FRAME_SIZE);
        return 0;
    }

    // Check if TCP frame data fits in RTU buffer (including CRC)
    size_t required_size = tcp_frame->length + MODBUS_CRC_SIZE;
    if (required_size > buffer_size)
    {
        ESP_LOGE(TAG, "RTU buffer too small: need %zu bytes, have %zu",
                 required_size, buffer_size);
        return 0;
    }

    // Copy ADU data
    memcpy(rtu_buffer, tcp_frame->adu_data, tcp_frame->length);
    size_t pos = tcp_frame->length;

    // Calculate and append CRC16 (little-endian)
    uint16_t crc = modbus_calculate_crc16(rtu_buffer, tcp_frame->length);
    rtu_buffer[pos++] = crc & 0xFF;        // CRC Low byte first
    rtu_buffer[pos++] = (crc >> 8) & 0xFF; // CRC High byte

    ESP_LOGD(TAG, "TCP->RTU conversion: %zu bytes -> %zu bytes (CRC=0x%04X)",
             tcp_frame->length, pos, crc);

    return pos;
}

esp_err_t modbus_rtu_to_tcp(const uint8_t *rtu_buffer, size_t rtu_length,
                            protocol_frame_t *tcp_frame, uint16_t original_tid)
{
    // Validate input parameters
    if (!rtu_buffer || !tcp_frame)
    {
        ESP_LOGE(TAG, "NULL pointer in RTU to TCP conversion");
        return ESP_ERR_INVALID_ARG;
    }

    if (rtu_length < MODBUS_RTU_MIN_FRAME_SIZE)
    {
        ESP_LOGE(TAG, "RTU frame too short: %zu bytes, minimum %d required",
                 rtu_length, MODBUS_RTU_MIN_FRAME_SIZE);
        return ESP_ERR_INVALID_ARG;
    }

    // Validate CRC first
    if (!modbus_validate_rtu_crc(rtu_buffer, rtu_length))
    {
        ESP_LOGE(TAG, "RTU frame CRC validation failed");
        return ESP_ERR_INVALID_CRC;
    }

    // Calculate TCP frame length (RTU length minus CRC)
    tcp_frame->length = rtu_length - MODBUS_CRC_SIZE;

    if (tcp_frame->length > MAX_DATA_LENGTH)
    {
        ESP_LOGE(TAG, "RTU data too long for TCP frame: %zu bytes, max %d",
                 tcp_frame->length, MAX_DATA_LENGTH);
        return ESP_ERR_INVALID_SIZE;
    }

    // Restore original TID and copy ADU data
    tcp_frame->tid = original_tid;

    // Copy ADU data without CRC
    memcpy(tcp_frame->adu_data, rtu_buffer, tcp_frame->length);

    ESP_LOGD(TAG, "RTU->TCP conversion: %zu bytes -> %zu bytes (TID=0x%04X)",
             rtu_length, tcp_frame->length, original_tid);

    return ESP_OK;
}

// ============================================================================
// Error Handling Functions
// ============================================================================

esp_err_t modbus_create_error_response(const protocol_frame_t *original_frame,
                                       uint8_t exception_code,
                                       protocol_frame_t *error_frame)
{
    if (!original_frame || !error_frame)
    {
        ESP_LOGE(TAG, "NULL pointer in error response creation");
        return ESP_ERR_INVALID_ARG;
    }

    // Validate exception code
    if (exception_code == 0 || exception_code > 0x0B)
    {
        ESP_LOGW(TAG, "Invalid exception code: 0x%02X", exception_code);
    }

    // Copy basic fields from original frame
    error_frame->tid = original_frame->tid;
    error_frame->length = 3; // Unit ID + Error Function Code + Exception Code

    // Copy unit ID from original
    error_frame->adu_data[0] = original_frame->adu_data[0]; // Unit ID

    // Set error function code (original function + 0x80)
    error_frame->adu_data[ADU_FCODE_INDEX] = original_frame->adu_data[ADU_FCODE_INDEX] | 0x80;

    // Set exception code
    error_frame->adu_data[2] = exception_code;

    ESP_LOGW(TAG, "Created error response: TID=0x%04X, Unit=0x%02X, Func=0x%02X, Exception=0x%02X",
             error_frame->tid, error_frame->adu_data[0],
             error_frame->adu_data[ADU_FCODE_INDEX], exception_code);

    return ESP_OK;
}
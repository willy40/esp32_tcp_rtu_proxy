#pragma once

// Standard C libraries
#include <string.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>

// FreeRTOS
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

// ESP-IDF Core
#include "esp_log.h"
#include "esp_err.h"

// ESP-IDF Drivers
#include "driver/uart.h"
#include "driver/gpio.h"

// ESP-IDF Networking
#include "lwip/sockets.h"
#include "lwip/inet.h"

// Project modules
#include "modbus.h"
#include "handlers.h"

#ifdef __cplusplus
extern "C"
{
#endif

// Configuration constants
#define TCP_PORT 502
#define MAX_BUF_SIZE 512
#define MAX_CLIENTS 2
#define DEFAULT_TIMEOUT 1000
#define QUEUE_SIZE 2

// RS232/UART Configuration
#define UART_SOURCE_CLK UART_SCLK_DEFAULT

// GPIO pins for UART (ESP32-S3)
#define UART_RTS_PIN UART_PIN_NO_CHANGE
#define UART_CTS_PIN UART_PIN_NO_CHANGE

// Modbus RTU specific
#define MODBUS_MAX_FRAME_SIZE 256
#define UART_BITS_PER_BYTE 10
#define TIMEOUT_MULTIPLIER 1.5f
#define MIN_TIMEOUT_MS 50
#define MAX_TIMEOUT_MS 5000
#define UART_BUF_SIZE MODBUS_MAX_FRAME_SIZE
#define TX_PIN_IDX 0
#define RX_PIN_IDX 1

    typedef enum
    {
        TCP = 0,
        RTU_OVER_TCP
    } modbus_mode_t;

    typedef struct
    {
        uint8_t chip_id;
        uint8_t enable_gpio;
        modbus_mode_t mode; // 0=MODBUS_TCP, 1=MODBUS_RTU_OVER_TCP
        uint16_t baud_rate;
        uint8_t data_bits;
        uint8_t stop_bits;
        uint8_t parity; // 0=NONE, 1=EVEN, 2=ODD
        uint8_t flow_control;
        TickType_t rx_timeout;
    } rs232_settings_t;

    // Client context structure
    typedef struct
    {
        int sock;
        struct sockaddr_in6 addr;
        uint8_t rx_buffer[MAX_BUF_SIZE];
        size_t rx_len;
        protocol_frame_t frame;
    } client_ctx_t;

    typedef struct
    {
        int len;
        int error_code;
    } rs232_result_t;

    // Error types
    typedef enum
    {
        RS232_ERR_NONE = 0,
        RS232_ERR_TIMEOUT,
        RS232_ERR_TRANSMISSION_FAILED,
        RS232_ERR_INVALID_RESPONSE,
        RS232_ERR_UART_ERROR
    } rs232_error_t;

    typedef struct
    {
        uint8_t channel;
        uint8_t duration;
        uint8_t direction;
    } channel_request_t;

    extern QueueHandle_t channel_queue;

    inline bool is_enable_gpio_active(uint8_t gpio)
    {
        return (gpio > 0 && gpio < 40);
    }

    // Public functions
    void proxy_server_main_loop(void);
#ifdef __cplusplus
}
#endif
#pragma once

// Standard C libraries
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <sys/stat.h>

// ESP-IDF Core
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_spiffs.h"
#include "esp_flash_spi_init.h"
#include "esp_private/esp_clk.h"
#include "spi_flash_mmap.h"

// ESP-IDF HTTP Server
#include "esp_http_server.h"

// Third-party libraries
#include "cJSON.h"

// Project modules
#include "wifi_service.h"
#include "system_setup.h"
#include "modbus.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define SCRATCH_BUFSIZE 8192

    typedef enum
    {
        API_UNKNOWN = 0,
        API_SCAN_NETWORKS,
        API_SYSTEM_STATUS,
        API_RESET,
        API_FEATURES,
        API_LIGHT_STATE,
        API_LIST_NETWORKS,
        API_WIFI_SETTINGS,
        API_FACTORY_RESET,
        API_WIFI_STATUS,
        API_CHANNEL_REQUEST,
        API_RS232_SETTINGS,
        API_UPLOAD_FIRMWARE
    } api_method_t;

// REST API Endpoints
#define RESET "restart"
#define SYSTEM_STATUS "systemStatus"
#define MQTT_STATUS "mqttStatus"
#define FEATURES "features"
#define LIGHT_STATE "lightState"
#define SCAN_NETWORKS "scanNetworks"
#define LIST_NETWORKS "listNetworks"
#define WIFI_SETTINGS "wifiSettings"
#define FACTORY_RESET "factoryReset"
#define WIFI_STATUS "wifiStatus"
#define RS232_SETTINGS "rs232Settings"
#define CHANNEL_REQUEST "channelRequest"
#define UPLOAD_FIRMWARE "uploadFirmware"

// HTTP Response Headers
#define HTTPD_HDR_200_STR "HTTP/1.1 200 OK\r\nCache-Control: no-cache, no-store, must-revalidate\r\nPragma: no-cache\r\nExpires: 0\r\nContent-Type: text/json\r\n\r\n"
#define HTTPD_HDR_202_STR "HTTP/1.1 202 Accepted\r\nContent-Type: text/html\r\n\r\n"
#define HTTPD_HDR_307_STR "HTTP/1.1 307 Temporary Redirect\r\nLocation: /\r\nContent-Type: text/html\r\n\r\n"
#define HTTPD_HDR_400_STR "HTTP/1.1 400 Bad Request\r\nContent-Type: text/html\r\n\r\n"
#define HTTPD_HDR_404_STR "HTTP/1.1 404 Not Found\r\nContent-Type: text/html\r\n\r\n"

// System Features JSON
#define FEATURES_JSON "{\"project\": true, \"security\": false, \"mqtt\": true, \"ntp\": true, \"ota\": true, \"upload_firmware\": true}"

// File extension check macro
#define IS_FILE_EXT(filename, ext) (strcasecmp(&filename[strlen(filename) - sizeof(ext) + 1], ext) == 0)

    // ============================================================================
    // Type Definitions
    // ============================================================================

    typedef struct async_resp_arg
    {
        httpd_handle_t hd;
        int fd;
        char *uri;
        int method;
        char *body; // Optional copied request body for async workers
        size_t body_len;
    } async_resp_arg_t;

    // ============================================================================
    // Function Declarations
    // ============================================================================

    // Utility functions
    void copy_post_data(httpd_req_t *req, async_resp_arg_t *resp_arg);
    esp_err_t set_content_type_from_file(httpd_req_t *req, const char *filename);

    // HTTP response handlers
    void rest_ok_with_content(char *content, void *arg);
    void rest_307(void *arg);
    void rest_404(void *arg);
    void rest_400(void *arg);

    // API handlers
    //void rest_system_status(void *arg);
    //void rest_rs232_settings_get(void *arg);
    //void rest_rs232_settings_post(void *arg);

    // Main HTTP handlers
    esp_err_t async_get_handler(httpd_req_t *req);
    esp_err_t async_rest_handler(httpd_req_t *req);
    // WebSocket handler
    esp_err_t handle_ws_req(httpd_req_t *req);

#ifdef __cplusplus
}
#endif
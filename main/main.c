// Standard C libraries
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

// FreeRTOS
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

// ESP-IDF Core
#include "esp_system.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_event.h"
#include "nvs_flash.h"

// ESP-IDF Networking
#include "esp_netif.h"
#include "esp_wifi.h"
#include "lwip/ip_addr.h"
#include "mdns.h"

// Project modules
#include "wifi_service.h"
#include "tcp_server.h"
#include "modbus.h"
#include "system_setup.h"

static const char *TAG = "main";

void app_main(void)
{
    ESP_LOGI(TAG, "Starting ESP32 Modbus TCP-RTU Proxy");

    // Initialize NVS
    nvsflash_init();
    spiffs_init();

    // Initialize WiFi service
    wifi_init();

    start_server();

    // Start TCP server
    proxy_server_main_loop();
}

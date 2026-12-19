file(GLOB_RECURSE SRC_FILES "${CMAKE_CURRENT_LIST_DIR}/*.c")
idf_component_register(SRCS ${SRC_FILES} 
                    INCLUDE_DIRS "." "include"
                    REQUIRES driver esp_driver_uart freertos esp_wifi esp_netif
                             nvs_flash esp_adc esp_http_server spiffs spi_flash app_update
)

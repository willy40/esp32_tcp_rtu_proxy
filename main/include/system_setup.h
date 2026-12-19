#pragma once

#include "nvs_flash.h"
#include "esp_err.h"
#include "esp_spiffs.h"
#include "led_strip.h"
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define CHECK_MALLOC(ptr)                                                         \
    do                                                                            \
    {                                                                             \
        if ((ptr) == NULL)                                                        \
        {                                                                         \
            ESP_LOGE(TAG, "Memory allocation failed: %s:%d", __FILE__, __LINE__); \
            abort();                                                              \
        }                                                                         \
    } while (0)

#define LED_GPIO GPIO_NUM_38
#define LED_INTENSITY 10

    void led_init(void);
    void spiffs_init(void);
    void nvsflash_init(void);

#ifdef __cplusplus
}
#endif

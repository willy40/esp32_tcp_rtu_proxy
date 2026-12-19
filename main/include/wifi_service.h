#pragma once

#include <stdint.h>
#include "freertos/semphr.h" // SemaphoreHandle_t
#include "esp_wifi_types.h"  // wifi_ap_record_t
#include "httpd.h"
#include "mdns.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define MAX_AP_NUM 20
#define WIFI_AP_SSID "TEST"
#define WIFI_AP_PASSWD "12345678"
#define DHCPS_OFFER_DNS 0x02
#define IP_STR_LEN 16
#define MB_MDNS_PORT 502

    extern char *ip_str;
    extern uint16_t ap_num;

    extern wifi_ap_record_t *ap_records;
    extern SemaphoreHandle_t wifi_connected_semaphore;
    extern SemaphoreHandle_t wifi_scan_complete_semaphore;

    typedef struct scan_result_s
    {
        char ssid[33];
        int8_t rssi;
        char bssid[18];
        uint8_t channel;
        int encryption_typ;
    } scan_result_t;

    typedef struct my_wifi_config_s
    {
        char hostname[33];
        char bssid[18];
        char password[65];
        uint8_t static_ip;
        uint32_t ip_addr;
        uint32_t gateway;
        uint32_t netmask;
        uint32_t dns1;
        uint32_t dns2;
    } my_wifi_config_t;

    extern scan_result_t *scan_results;
    extern esp_netif_t *esp_netif_ap;

    void wifi_init(void);
    void wifi_start_scan(void);

#ifdef __cplusplus
}
#endif
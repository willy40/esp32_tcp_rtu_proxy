// Standard C libraries
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// FreeRTOS
#include "freertos/FreeRTOS.h"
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

#define TAG "wifi_service"

char *ip_str;
uint16_t ap_num;

SemaphoreHandle_t wifi_connected_semaphore;
SemaphoreHandle_t wifi_scan_complete_semaphore;
esp_netif_t *esp_netif_ap = NULL;
esp_netif_t *esp_netif_sta = NULL;

scan_result_t *scan_results = NULL;

void wifi_start_scan(void)
{
    ap_num = 0;
    ESP_ERROR_CHECK(esp_wifi_scan_start(NULL, false));
}

static void event_handler_wifi_sta_start(void *arg, esp_event_base_t event_base,
                                         int32_t event_id, void *event_data)
{
}

static void event_handler_wifi_sta_disconnected(void *arg, esp_event_base_t event_base,
                                                int32_t event_id, void *event_data)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_connect());
}

static void event_handler_wifi_scan_done(void *arg, esp_event_base_t event_base,
                                         int32_t event_id, void *event_data)
{

    wifi_ap_record_t *ap_records = malloc(sizeof(wifi_ap_record_t) * MAX_AP_NUM);

    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&ap_num));
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&ap_num, ap_records));

    for (int i = 0; i < ap_num; i++)
    {
        strlcpy(scan_results[i].ssid, (char *)ap_records[i].ssid, 33);
        snprintf(scan_results[i].bssid, 18, "%02x:%02x:%02x:%02x:%02x:%02x",
                 ap_records[i].bssid[0], ap_records[i].bssid[1], ap_records[i].bssid[2],
                 ap_records[i].bssid[3], ap_records[i].bssid[4], ap_records[i].bssid[5]);
        scan_results[i].rssi = ap_records[i].rssi;
        scan_results[i].channel = ap_records[i].primary;
        scan_results[i].encryption_typ = ap_records[i].authmode;

        ESP_LOGI(TAG, "Found AP: SSID=%s, RSSI=%d", ap_records[i].ssid, ap_records[i].rssi);
    }
    free(ap_records);

    xSemaphoreGive(wifi_scan_complete_semaphore);
    ESP_LOGI(TAG, "Scan done.");
}

static void event_handler_ip_got_ip(void *arg, esp_event_base_t event_base,
                                    int32_t event_id, void *event_data)
{
    ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;

    // Po uzyskaniu IPv4, utwórz IPv6 link-local
    esp_err_t err = esp_netif_create_ip6_linklocal(esp_netif_sta);
    if (err == ESP_OK)
    {
        ESP_LOGI(TAG, "IPv6 link-local created for STA");
    }
    else
    {
        ESP_LOGW(TAG, "Failed to create IPv6 link-local for STA: %s", esp_err_to_name(err));
    }

    start_server();

    ESP_LOGI(TAG, "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
    xSemaphoreGive(wifi_connected_semaphore);
}

static void event_handler_ip_got_ip6(void *arg, esp_event_base_t event_base,
                                     int32_t event_id, void *event_data)
{
    ip_event_got_ip6_t *event = (ip_event_got_ip6_t *)event_data;
    ESP_LOGI(TAG, "Got IPv6 address: " IPV6STR, IPV62STR(event->ip6_info.ip));
}

static void wifi_init_softap(my_wifi_config_t *cfg)
{
    esp_netif_ap = esp_netif_create_default_wifi_ap();

    wifi_config_t wifi_ap_config = {
        .ap = {
            .ssid = WIFI_AP_SSID,
            .ssid_len = strlen(WIFI_AP_SSID),
            .password = WIFI_AP_PASSWD,
            .max_connection = 2,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {
                .required = false,
            },
        },
    };

    if (strlen(WIFI_AP_PASSWD) == 0)
    {
        wifi_ap_config.ap.authmode = WIFI_AUTH_OPEN;
    }

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_ap_config));
    ESP_ERROR_CHECK(esp_netif_set_hostname(esp_netif_ap, cfg == NULL ? WIFI_AP_SSID : cfg->hostname));

    ESP_LOGI(TAG, "wifi_init_softap finished. SSID:%s password:%s",
             WIFI_AP_SSID, WIFI_AP_PASSWD);
}

static void wifi_init_sta(my_wifi_config_t *cfg)
{
    esp_netif_sta = esp_netif_create_default_wifi_sta();

    // Initialize and start WiFi
    wifi_config_t wifi_config = {
        .sta = {
            .ssid = "",
            .password = "",
            .scan_method = WIFI_ALL_CHANNEL_SCAN,
            .sort_method = WIFI_CONNECT_AP_BY_SIGNAL,
            .threshold.rssi = -127,
            .threshold.authmode = WIFI_AUTH_OPEN,
            .threshold.rssi_5g_adjustment = 0,
            .failure_retry_cnt = 10,
            /* Authmode threshold resets to WPA2 as default if password matches WPA2 standards (password len => 8).
             * If you want to connect the device to deprecated WEP/WPA networks, Please set the threshold value
             * to WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK and set the password with length and format matching to
             * WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK standards.
             */
            .sae_pwe_h2e = WPA3_SAE_PWE_BOTH,
        },
    };

    if (cfg != NULL)
    {
        strlcpy((char *)wifi_config.sta.ssid, (char *)cfg->bssid, sizeof(wifi_config.sta.ssid));
        strlcpy((char *)wifi_config.sta.password, (char *)cfg->password, sizeof(wifi_config.sta.password));
    }

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_netif_set_hostname(esp_netif_sta, cfg == NULL ? WIFI_AP_SSID : cfg->hostname));
}

void softap_set_dns_default(esp_netif_t *esp_netif_ap)
{
    esp_netif_dns_info_t dns;
    dns.ip.u_addr.ip4.addr = ipaddr_addr("192.168.4.1");
    dns.ip.type = IPADDR_TYPE_V4;

    uint8_t dhcps_offer_option = DHCPS_OFFER_DNS;
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_dhcps_stop(esp_netif_ap));
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_dhcps_option(esp_netif_ap, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &dhcps_offer_option, sizeof(dhcps_offer_option)));
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_set_dns_info(esp_netif_ap, ESP_NETIF_DNS_MAIN, &dns));
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_dhcps_start(esp_netif_ap));
}

my_wifi_config_t *get_my_wifi_config(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("wifi", NVS_READONLY, &nvs);

    if (err == ESP_OK)
    {
        my_wifi_config_t *cfg = malloc(sizeof(my_wifi_config_t));
        CHECK_MALLOC(cfg);
        memset(cfg, 0, sizeof(my_wifi_config_t));

        size_t hostname_len = sizeof(cfg->hostname);
        size_t ssid_len = sizeof(cfg->bssid);
        size_t password_len = sizeof(cfg->password);

        nvs_get_str(nvs, "hostname", cfg->hostname, &hostname_len);
        nvs_get_str(nvs, "ssid", (char *)cfg->bssid, &ssid_len);
        nvs_get_str(nvs, "password", (char *)cfg->password, &password_len);
        nvs_get_u8(nvs, "static_ip", &cfg->static_ip);
        nvs_get_u32(nvs, "local_ip", &cfg->ip_addr);
        nvs_get_u32(nvs, "gateway_ip", &cfg->gateway);
        nvs_get_u32(nvs, "subnet_mask", &cfg->netmask);
        nvs_get_u32(nvs, "dns_ip_1", &cfg->dns1);
        nvs_get_u32(nvs, "dns_ip_2", &cfg->dns2);
        nvs_close(nvs);
        return cfg;
    }

    ESP_LOGI(TAG, "No WiFi configuration found in NVS");
    return NULL;
}

void wifi_init(void)
{
    wifi_connected_semaphore = xSemaphoreCreateBinary();
    wifi_scan_complete_semaphore = xSemaphoreCreateBinary();

    scan_results = malloc(sizeof(scan_result_t) * MAX_AP_NUM);
    CHECK_MALLOC(scan_results);

    ip_str = malloc(IP_STR_LEN);
    CHECK_MALLOC(ip_str);
    ap_num = 0;

    my_wifi_config_t *my_cfg = get_my_wifi_config();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_START, &event_handler_wifi_sta_start, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, &event_handler_wifi_sta_disconnected, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_SCAN_DONE, &event_handler_wifi_scan_done, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler_ip_got_ip, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_GOT_IP6, &event_handler_ip_got_ip6, NULL));

    /*Initialize WiFi */
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));

    /* Initialize AP */
    ESP_LOGI(TAG, "Initializing SoftAP/STA");
    wifi_init_softap(my_cfg);
    wifi_init_sta(my_cfg);

    /* Start WiFi */
    ESP_ERROR_CHECK(esp_wifi_start());

    /* Link ap with IPv6*/
    ESP_ERROR_CHECK(esp_netif_create_ip6_linklocal(esp_netif_ap)); // dla AP

    softap_set_dns_default(esp_netif_ap);
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_ps(WIFI_PS_NONE));

    ESP_ERROR_CHECK(mdns_init());

    const char *hostname = my_cfg && strlen(my_cfg->hostname) > 0 ? my_cfg->hostname : WIFI_AP_SSID;

    // set mDNS hostname (required if you want to advertise services)
    ESP_ERROR_CHECK(mdns_hostname_set(hostname));
    ESP_LOGI(TAG, "mdns hostname set to: [%s]", hostname);

    // set default mDNS instance name
    ESP_ERROR_CHECK(mdns_instance_name_set("ESP32 with mDNS"));

    // structure with TXT records
    mdns_txt_item_t serviceTxtData[] = {
        {"board", "esp32"},
        {"version", "1.0"},
        {"type", "modbus-proxy"},
        {"vendor", "espressif"},
        {"model", "s8n16"}};

    // initialize multiple services for better Windows compatibility
    ESP_ERROR_CHECK(mdns_service_add("ESP32-ModbusProxy", "_http", "_tcp", 80, serviceTxtData, 5));
    ESP_ERROR_CHECK(mdns_service_add("ESP32-ModbusProxy", "_modbus", "_tcp", 502, serviceTxtData, 5));

    // Add Windows-compatible SMB-like service for network discovery
    ESP_ERROR_CHECK(mdns_service_add("ESP32-ModbusProxy", "_device-info", "_tcp", 0, serviceTxtData, 5));

    if (my_cfg != NULL)
    {
        ESP_ERROR_CHECK(esp_wifi_connect());
        free(my_cfg);
    }
}

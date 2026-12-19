#include "nvs_flash.h"
#include "nvs.h"
#include "esp_err.h"
#include "esp_partition.h" // esp_partition_get
#include "handlers.h"
#include <lwip/ip_addr.h> // ipaddr_addr declaration
#include "esp_wifi.h"     // esp_wifi_sta_get_ap_info
#include <esp_http_server.h>
#include "tcp_server.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "HANDLERS"

uint8_t led_state = 0;

static char *esp_status_to_json(void);
static char *wifi_status_to_json(void);
static void close_async_resp_arg(async_resp_arg_t *resp_arg);

static inline uint8_t get_uint8_value(const cJSON *item)
{
    if (item->type == cJSON_Number)
    {
        return (uint8_t)item->valueint;
    }
    else if (item->type == cJSON_String)
    {
        return (uint8_t)atoi(item->valuestring);
    }
    return 0;
}

static api_method_t get_api_method(const char *method)
{
    if (strcmp(method, SCAN_NETWORKS) == 0)
        return API_SCAN_NETWORKS;
    if (strcmp(method, SYSTEM_STATUS) == 0)
        return API_SYSTEM_STATUS;
    if (strcmp(method, RESET) == 0)
        return API_RESET;
    if (strcmp(method, FEATURES) == 0)
        return API_FEATURES;
    if (strcmp(method, LIGHT_STATE) == 0)
        return API_LIGHT_STATE;
    if (strcmp(method, LIST_NETWORKS) == 0)
        return API_LIST_NETWORKS;
    if (strcmp(method, WIFI_SETTINGS) == 0)
        return API_WIFI_SETTINGS;
    if (strcmp(method, FACTORY_RESET) == 0)
        return API_FACTORY_RESET;
    if (strcmp(method, WIFI_STATUS) == 0)
        return API_WIFI_STATUS;
    if (strcmp(method, CHANNEL_REQUEST) == 0)
        return API_CHANNEL_REQUEST;
    if (strcmp(method, RS232_SETTINGS) == 0)
        return API_RS232_SETTINGS;
    if (strcmp(method, UPLOAD_FIRMWARE) == 0)
        return API_UPLOAD_FIRMWARE;  // <-- dodane
    return API_UNKNOWN;
}

static char *extract_api_method(const char *uri)
{
    const char *rest_prefix = "/rest/";
    size_t prefix_len = strlen(rest_prefix);
    if (strncmp(uri, rest_prefix, prefix_len) != 0)
    {
        return NULL;
    }
    const char *method_start = uri + prefix_len;
    // Find end of method (before '?', '#', or end)
    size_t method_len = strcspn(method_start, "?#/");
    static char method[64];
    if (method_len >= sizeof(method))
    {
        return NULL;
    }
    strncpy(method, method_start, method_len);
    method[method_len] = '\0';
    return method;
}

static char *get_path_from_uri(char *dest, char *base_path, const char *uri, size_t destsize)
{
    const size_t base_pathlen = strlen(base_path);
    size_t pathlen = strlen(uri);

    const char *quest = strchr(uri, '?');
    if (quest)
    {
        pathlen = MIN(pathlen, quest - uri);
    }
    const char *hash = strchr(uri, '#');
    if (hash)
    {
        pathlen = MIN(pathlen, hash - uri);
    }

    if (base_pathlen + pathlen + 1 > destsize)
    {
        /* Full path string won't fit into destination buffer */
        return NULL;
    }

    /* Construct full path (base + path) */
    strcpy(dest, base_path);
    strlcpy(dest + base_pathlen, uri, pathlen + 1);

    /* Return pointer to path, skipping the base */
    return dest + base_pathlen;
}

void rest_ok_with_content(char *content, void *arg)
{
    httpd_socket_send(((async_resp_arg_t *)arg)->hd, ((async_resp_arg_t *)arg)->fd, HTTPD_HDR_200_STR, strlen(HTTPD_HDR_200_STR), 0);

    if (content)
    {
        httpd_socket_send(((async_resp_arg_t *)arg)->hd, ((async_resp_arg_t *)arg)->fd, content, strlen(content), 0);
    }

    close_async_resp_arg((async_resp_arg_t *)arg);
}

void rest_307(void *arg)
{
    httpd_socket_send(((async_resp_arg_t *)arg)->hd, ((async_resp_arg_t *)arg)->fd, HTTPD_HDR_307_STR, strlen(HTTPD_HDR_307_STR), 0);
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;
    if (resp_arg->body)
    {
        free(resp_arg->body);
        resp_arg->body = NULL;
    }

    close_async_resp_arg((async_resp_arg_t *)arg);
}

void rest_404(void *arg)
{
    httpd_socket_send(((async_resp_arg_t *)arg)->hd, ((async_resp_arg_t *)arg)->fd, HTTPD_HDR_404_STR, strlen(HTTPD_HDR_404_STR), 0);
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;
    if (resp_arg->body)
    {
        free(resp_arg->body);
        resp_arg->body = NULL;
    }

    close_async_resp_arg((async_resp_arg_t *)arg);
}

void rest_400(void *arg)
{
    httpd_socket_send(((async_resp_arg_t *)arg)->hd, ((async_resp_arg_t *)arg)->fd, HTTPD_HDR_400_STR, strlen(HTTPD_HDR_400_STR), 0);
    /* Free the body if it was allocated */
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;
    if (resp_arg->body)
    {
        free(resp_arg->body);
        resp_arg->body = NULL;
    }
    close_async_resp_arg((async_resp_arg_t *)arg);
}

static void ota_upload_handler(void *arg) {
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;
    rest_ok_with_content(resp_arg->body ? resp_arg->body : "{\"status\":\"accepted\"}", resp_arg);
}

static void rest_wifi_settings_post(void *arg)
{
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;
    if (!resp_arg->body || resp_arg->body_len == 0)
    {
        rest_400(arg);
        return;
    }

    cJSON *root = cJSON_Parse(resp_arg->body);
    if (!root)
    {
        rest_400(arg);
        return;
    }

    // Pobierz pola z JSON
    const cJSON *ssid = cJSON_GetObjectItemCaseSensitive(root, "ssid");
    const cJSON *password = cJSON_GetObjectItemCaseSensitive(root, "password");
    const cJSON *hostname = cJSON_GetObjectItemCaseSensitive(root, "hostname");
    const cJSON *static_ip_config = cJSON_GetObjectItemCaseSensitive(root, "static_ip_config");
    const cJSON *local_ip = cJSON_GetObjectItemCaseSensitive(root, "local_ip");
    const cJSON *gateway_ip = cJSON_GetObjectItemCaseSensitive(root, "gateway_ip");
    const cJSON *subnet_mask = cJSON_GetObjectItemCaseSensitive(root, "subnet_mask");
    const cJSON *dns_ip_1 = cJSON_GetObjectItemCaseSensitive(root, "dns_ip_1");
    const cJSON *dns_ip_2 = cJSON_GetObjectItemCaseSensitive(root, "dns_ip_2");

    // Otwórz NVS
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("wifi", NVS_READWRITE, &nvs);
    if (err != ESP_OK)
    {
        cJSON_Delete(root);
        rest_400(arg);
        return;
    }

    uint32_t ip;

    // Zapisz ustawienia do NVS
    if (ssid && cJSON_IsString(ssid))
        nvs_set_str(nvs, "ssid", ssid->valuestring);
    if (password && cJSON_IsString(password))
        nvs_set_str(nvs, "password", password->valuestring);
    if (hostname && cJSON_IsString(hostname))
        nvs_set_str(nvs, "hostname", hostname->valuestring);
    if (static_ip_config && cJSON_IsBool(static_ip_config))
        nvs_set_u8(nvs, "static_ip", cJSON_IsTrue(static_ip_config));
    if (local_ip && cJSON_IsString(local_ip))
    {
        ip = ipaddr_addr(local_ip->valuestring);
        nvs_set_u32(nvs, "local_ip", ip);
    }
    if (gateway_ip && cJSON_IsString(gateway_ip))
    {
        ip = ipaddr_addr(gateway_ip->valuestring);
        nvs_set_u32(nvs, "gateway_ip", ip);
    }
    if (subnet_mask && cJSON_IsString(subnet_mask))
    {
        ip = ipaddr_addr(subnet_mask->valuestring);
        nvs_set_u32(nvs, "subnet_mask", ip);
    }
    if (dns_ip_1 && cJSON_IsString(dns_ip_1))
    {
        ip = ipaddr_addr(dns_ip_1->valuestring);
        nvs_set_u32(nvs, "dns_ip_1", ip);
    }
    if (dns_ip_2 && cJSON_IsString(dns_ip_2))
    {
        ip = ipaddr_addr(dns_ip_2->valuestring);
        nvs_set_u32(nvs, "dns_ip_2", ip);
    }

    nvs_commit(nvs);
    nvs_close(nvs);

    cJSON_Delete(root);
    rest_ok_with_content("{\"status\":\"ok\"}", resp_arg);
}

static void rest_wifi_settings_get(void *arg)
{
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;
    cJSON *root = cJSON_CreateObject();

    nvs_handle_t nvs;
    esp_err_t err = nvs_open("wifi", NVS_READONLY, &nvs);

    char ssid[33] = {0};
    char password[65] = {0};
    char hostname[33] = {0};
    char local_ip[16] = {0};
    char gateway_ip[16] = {0};
    char subnet_mask[16] = {0};
    char dns_ip_1[16] = {0};
    char dns_ip_2[16] = {0};
    uint8_t static_ip_config = 0;

    if (err == ESP_OK)
    {
        size_t len;

        len = sizeof(ssid);
        nvs_get_str(nvs, "ssid", ssid, &len);

        len = sizeof(password);
        nvs_get_str(nvs, "password", password, &len);

        len = sizeof(hostname);
        nvs_get_str(nvs, "hostname", hostname, &len);

        nvs_get_u8(nvs, "static_ip_config", &static_ip_config);

        len = sizeof(local_ip);
        nvs_get_str(nvs, "local_ip", local_ip, &len);

        len = sizeof(gateway_ip);
        nvs_get_str(nvs, "gateway_ip", gateway_ip, &len);

        len = sizeof(subnet_mask);
        nvs_get_str(nvs, "subnet_mask", subnet_mask, &len);

        len = sizeof(dns_ip_1);
        nvs_get_str(nvs, "dns_ip_1", dns_ip_1, &len);

        len = sizeof(dns_ip_2);
        nvs_get_str(nvs, "dns_ip_2", dns_ip_2, &len);

        nvs_close(nvs);
    }

    cJSON_AddStringToObject(root, "ssid", ssid);
    cJSON_AddStringToObject(root, "password", password);
    cJSON_AddStringToObject(root, "hostname", hostname);
    cJSON_AddBoolToObject(root, "static_ip_config", static_ip_config ? true : false);

    if (static_ip_config)
    {
        cJSON_AddStringToObject(root, "local_ip", local_ip);
        cJSON_AddStringToObject(root, "gateway_ip", gateway_ip);
        cJSON_AddStringToObject(root, "subnet_mask", subnet_mask);
        cJSON_AddStringToObject(root, "dns_ip_1", dns_ip_1);
        cJSON_AddStringToObject(root, "dns_ip_2", dns_ip_2);
    }

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    rest_ok_with_content(json_str, resp_arg);
    free(json_str);
}

static void rest_factory_reset(void *arg)
{
    nvs_flash_erase();
    rest_ok_with_content("{\"status\":\"ok\"}", arg);
    esp_restart();
}

static void rest_scan_wifi(void *arg)
{
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;
    wifi_start_scan();

    httpd_socket_send(resp_arg->hd, resp_arg->fd, HTTPD_HDR_202_STR, strlen(HTTPD_HDR_202_STR), 0);

    if (resp_arg->body)
    {
        free(resp_arg->body);
        resp_arg->body = NULL;
    }

    close_async_resp_arg(resp_arg);
}

static void rest_list_networks(void *arg)
{
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;
    xSemaphoreTake(wifi_scan_complete_semaphore, portMAX_DELAY);

    cJSON *root = cJSON_CreateObject();
    cJSON *networks = cJSON_CreateArray();

    for (int i = 0; i < ap_num; i++)
    {
        cJSON *ap_item = cJSON_CreateObject();
        cJSON_AddStringToObject(ap_item, "ssid", scan_results[i].ssid);
        cJSON_AddNumberToObject(ap_item, "rssi", scan_results[i].rssi);
        cJSON_AddStringToObject(ap_item, "bssid", scan_results[i].bssid);
        cJSON_AddNumberToObject(ap_item, "channel", scan_results[i].channel);
        cJSON_AddNumberToObject(ap_item, "encryption_typ", scan_results[i].encryption_typ);
        cJSON_AddItemToArray(networks, ap_item);
    }

    cJSON_AddItemToObject(root, "networks", networks);

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    rest_ok_with_content(json_str, resp_arg);
    free(json_str);
}

static void rest_wifi_status(void *arg)
{
    char *json_str = wifi_status_to_json();

    rest_ok_with_content(json_str, (async_resp_arg_t *)arg);
    free(json_str);
}

static void rest_rs232_settings_get(void *arg)
{
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;
    cJSON *root = cJSON_CreateObject();

    nvs_handle_t nvs;
    esp_err_t err = nvs_open("rs232", NVS_READONLY, &nvs);

    // Default values
    uint8_t baud_rate = 1;
    uint8_t data_bits = 1;
    uint8_t stop_bits = 1;
    uint8_t parity = 0; // 0=NONE, 1=EVEN, 2=ODD
    uint8_t chip_id = 0;
    uint8_t enable_gpio = 10;
    uint8_t flow_control = 0;
    uint8_t modbus_mode = 0;

    if (err == ESP_OK)
    {
        nvs_get_u8(nvs, "baudRate", &baud_rate);
        nvs_get_u8(nvs, "dataBits", &data_bits);
        nvs_get_u8(nvs, "stopBits", &stop_bits);
        nvs_get_u8(nvs, "parity", &parity);
        nvs_get_u8(nvs, "chipId", &chip_id);
        nvs_get_u8(nvs, "enableGpio", &enable_gpio);
        nvs_get_u8(nvs, "flowControl", &flow_control);
        nvs_get_u8(nvs, "modbusMode", &modbus_mode);
        nvs_close(nvs);
    }

    cJSON_AddNumberToObject(root, "baudRate", baud_rate);
    cJSON_AddNumberToObject(root, "dataBits", data_bits);
    cJSON_AddNumberToObject(root, "stopBits", stop_bits);
    cJSON_AddNumberToObject(root, "parity", parity);
    cJSON_AddNumberToObject(root, "chipId", chip_id);
    cJSON_AddNumberToObject(root, "enableGpio", enable_gpio);
    cJSON_AddNumberToObject(root, "flowControl", flow_control);
    cJSON_AddNumberToObject(root, "modbusMode", modbus_mode);

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    rest_ok_with_content(json_str, resp_arg);
    free(json_str);
}

static void rest_rs232_settings_post(void *arg)
{
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;

    if (!resp_arg->body || resp_arg->body_len == 0)
    {
        ESP_LOGW(TAG, "RS232 settings: empty body");
        rest_400(arg);
        return;
    }

    cJSON *root = cJSON_Parse(resp_arg->body);
    if (!root)
    {
        ESP_LOGE(TAG, "RS232 settings: invalid JSON");
        rest_400(arg);
        return;
    }

    // Extract JSON fields
    const cJSON *baud_rate = cJSON_GetObjectItemCaseSensitive(root, "baudRate");
    const cJSON *data_bits = cJSON_GetObjectItemCaseSensitive(root, "dataBits");
    const cJSON *stop_bits = cJSON_GetObjectItemCaseSensitive(root, "stopBits");
    const cJSON *parity = cJSON_GetObjectItemCaseSensitive(root, "parity");
    const cJSON *chip_id = cJSON_GetObjectItemCaseSensitive(root, "chipId");
    const cJSON *enable_gpio = cJSON_GetObjectItemCaseSensitive(root, "enableGpio");
    const cJSON *flow_control = cJSON_GetObjectItemCaseSensitive(root, "flowControl");
    const cJSON *modbus_mode = cJSON_GetObjectItemCaseSensitive(root, "modbusMode");

    // Open NVS storage
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("rs232", NVS_READWRITE, &nvs);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to open NVS for RS232: %s", esp_err_to_name(err));
        cJSON_Delete(root);
        rest_400(arg);
        return;
    }

    // Save settings to NVS
    if (baud_rate)
    {
        uint16_t baud = get_uint8_value(baud_rate);
        nvs_set_u8(nvs, "baudRate", baud);
        ESP_LOGI(TAG, "Saved baud rate: %u", baud);
    }

    if (data_bits)
    {
        uint8_t bits = get_uint8_value(data_bits);
        nvs_set_u8(nvs, "dataBits", bits);
        ESP_LOGI(TAG, "Saved data bits: %u", bits);
    }

    if (stop_bits)
    {
        uint8_t bits = get_uint8_value(stop_bits);
        nvs_set_u8(nvs, "stopBits", bits);
        ESP_LOGI(TAG, "Saved stop bits: %u", bits);
    }

    if (parity)
    {
        uint8_t par = get_uint8_value(parity);
        nvs_set_u8(nvs, "parity", par);
        ESP_LOGI(TAG, "Saved parity: %u", par);
    }

    if (chip_id)
    {
        uint16_t id = get_uint8_value(chip_id);
        nvs_set_u8(nvs, "chipId", id);
        ESP_LOGI(TAG, "Saved chip ID: %u", id);
    }

    if (enable_gpio)
    {
        uint8_t gpio = get_uint8_value(enable_gpio);
        nvs_set_u8(nvs, "enableGpio", gpio);
        ESP_LOGI(TAG, "Saved enable GPIO: %u", gpio);
    }

    if (flow_control)
    {
        uint8_t flow = get_uint8_value(flow_control);
        nvs_set_u8(nvs, "flowControl", flow);
        ESP_LOGI(TAG, "Saved enable FlowControl: %u", flow);
    }

    if (modbus_mode)
    {
        uint8_t mode = get_uint8_value(modbus_mode);
        nvs_set_u8(nvs, "modbusMode", mode);
        ESP_LOGI(TAG, "Saved modebus mode: %u", mode);
    }

    nvs_commit(nvs);
    nvs_close(nvs);
    cJSON_Delete(root);

    ESP_LOGI(TAG, "RS232 settings saved successfully");
    rest_ok_with_content("{\"status\":\"ok\"}", resp_arg);
}

static void rest_system_status(void *arg)
{
    char *json_str = esp_status_to_json();

    rest_ok_with_content(json_str, (async_resp_arg_t *)arg);
    free(json_str);
}

static void rest_system_restart(void *arg)
{
    rest_307(arg);
    esp_restart();
}

static void rest_system_features(void *arg)
{
    rest_ok_with_content(FEATURES_JSON, (async_resp_arg_t *)arg);
}

static void rest_system_led_state(void *arg)
{
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;

    if (!resp_arg->body || resp_arg->body_len == 0)
    {
        rest_400(arg);
        return;
    }

    cJSON *root = cJSON_Parse(resp_arg->body);
    if (!root)
    {
        ESP_LOGE(TAG, "Failed to parse JSON");
        rest_400(arg);
        return;
    }

    const cJSON *len_on_r = cJSON_GetObjectItemCaseSensitive(root, "led_on_r");
    if (!len_on_r || !cJSON_IsBool(len_on_r))
    {
        ESP_LOGW(TAG, "Invalid 'led_on_r' field");
        cJSON_Delete(root);
        rest_400(arg);
        return;
    }

    bool led_on = (len_on_r->type == cJSON_True);
    ESP_LOGI(TAG, "LED state: %s", led_on ? "ON" : "OFF");

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddStringToObject(resp, "status", "ok");
    cJSON_AddBoolToObject(resp, "led_on", led_on);

    char *resp_str = cJSON_PrintUnformatted(resp);
    cJSON_Delete(root);
    cJSON_Delete(resp);

    rest_ok_with_content(resp_str, resp_arg);
    free(resp_str);
}

// Obsługa POST /rest/channelRequest
static void rest_channel_request_post(void *arg)
{
    async_resp_arg_t *resp_arg = (async_resp_arg_t *)arg;
    if (!resp_arg->body || resp_arg->body_len == 0)
    {
        rest_400(arg);
        return;
    }

    cJSON *root = cJSON_Parse(resp_arg->body);
    if (!root)
    {
        rest_400(arg);
        return;
    }

    // Pobierz pola z JSON
    const cJSON *channel = cJSON_GetObjectItemCaseSensitive(root, "channel");
    const cJSON *duration = cJSON_GetObjectItemCaseSensitive(root, "duration");
    const cJSON *direction = cJSON_GetObjectItemCaseSensitive(root, "direction");

    channel_request_t req = {
        .channel = get_uint8_value(channel),
        .duration = get_uint8_value(duration),
        .direction = (strcmp(direction->valuestring, "up") == 0) ? 1 : 0};

    cJSON_Delete(root);
    xQueueSend(channel_queue, &req, portMAX_DELAY);
    rest_ok_with_content("{\"status\":\"ok\"}", resp_arg);
}

static void ws_async_send(void *arg)
{
    httpd_ws_frame_t ws_pkt;
    struct async_resp_arg *resp_arg = arg;

    led_state = !led_state;
    // gpio_set_level(LED_PIN, led_state);

    char buff[4];
    memset(buff, 0, sizeof(buff));
    sprintf(buff, "%d", led_state);

    memset(&ws_pkt, 0, sizeof(httpd_ws_frame_t));
    ws_pkt.payload = (uint8_t *)buff;
    ws_pkt.len = strlen(buff);
    ws_pkt.type = HTTPD_WS_TYPE_TEXT;

    static size_t max_clients = CONFIG_LWIP_MAX_LISTENING_TCP;
    size_t fds = max_clients;
    int client_fds[max_clients];

    esp_err_t ret = httpd_get_client_list(resp_arg->hd, &fds, client_fds);

    if (ret != ESP_OK)
    {
        return;
    }

    for (int i = 0; i < fds; i++)
    {
        int client_info = httpd_ws_get_fd_info(resp_arg->hd, client_fds[i]);
        if (client_info == HTTPD_WS_CLIENT_WEBSOCKET)
        {
            httpd_ws_send_frame_async(resp_arg->hd, client_fds[i], &ws_pkt);
        }
    }
    free(resp_arg);
}

static esp_err_t trigger_async_send(httpd_handle_t handle, httpd_req_t *req)
{
    struct async_resp_arg *resp_arg = malloc(sizeof(struct async_resp_arg));
    CHECK_MALLOC(resp_arg);

    resp_arg->hd = req->handle;
    resp_arg->fd = httpd_req_to_sockfd(req);
    return httpd_queue_work(handle, ws_async_send, resp_arg);
}

static httpd_work_fn_t get_rest_work_function(const httpd_req_t *req)
{
    char *method = extract_api_method(req->uri);
    
    bool is_post = (req->method == HTTP_POST);
    bool is_get = (req->method == HTTP_GET);
    
    api_method_t api = get_api_method(method);
    
    switch (api)
    {
    case API_SCAN_NETWORKS:
        return rest_scan_wifi;
        break;
    case API_SYSTEM_STATUS:
        return rest_system_status;
        break;
    case API_RESET:
        return rest_system_restart;
        break;
    case API_FEATURES:
        return rest_system_features;
        break;
    case API_LIGHT_STATE:
        return rest_system_led_state;
        break;
    case API_LIST_NETWORKS:
        return rest_list_networks;
        break;
    case API_WIFI_SETTINGS:
        if (is_post)
            return rest_wifi_settings_post;
        if (is_get)
            return rest_wifi_settings_get;
        break;
    case API_FACTORY_RESET:
        return rest_factory_reset;
        break;
    case API_WIFI_STATUS:
        return rest_wifi_status;
        break;
    case API_CHANNEL_REQUEST:
        if (is_post)
            return rest_channel_request_post;
        break;
    case API_RS232_SETTINGS:
        if (is_get)
            return rest_rs232_settings_get;
        if (is_post)
            return rest_rs232_settings_post;
        break;
    case API_UPLOAD_FIRMWARE:
        if (is_post)
            return ota_upload_handler;
        break;    
    case API_UNKNOWN:
            return rest_404;
        break;
        }
        
    return rest_404;
}
    
esp_err_t handle_ws_req(httpd_req_t *req)
    {
        if (req->method == HTTP_GET)
        {
            ESP_LOGI(TAG, "Handshake done, the new connection was opened");
            return ESP_OK;
        }
    
        httpd_ws_frame_t ws_pkt;
        uint8_t *buf = NULL;
        memset(&ws_pkt, 0, sizeof(httpd_ws_frame_t));
        ws_pkt.type = HTTPD_WS_TYPE_TEXT;
        esp_err_t ret = httpd_ws_recv_frame(req, &ws_pkt, 0);
        if (ret != ESP_OK)
        {
            ESP_LOGE(TAG, "httpd_ws_recv_frame failed to get frame len with %d", ret);
            return ret;
        }
    
        if (ws_pkt.len)
        {
            buf = calloc(1, ws_pkt.len + 1);
            if (buf == NULL)
            {
                ESP_LOGE(TAG, "Failed to calloc memory for buf");
                return ESP_ERR_NO_MEM;
            }
    
            ws_pkt.payload = buf;
            ret = httpd_ws_recv_frame(req, &ws_pkt, ws_pkt.len);
            if (ret != ESP_OK)
            {
                ESP_LOGE(TAG, "httpd_ws_recv_frame failed with %d", ret);
                free(buf);
                return ret;
            }
    
            ESP_LOGI(TAG, "Got packet with message: %s", ws_pkt.payload);
        }
    
        ESP_LOGI(TAG, "frame type: %d, len %d", ws_pkt.type, ws_pkt.len);
    
        if (ws_pkt.type == HTTPD_WS_TYPE_TEXT)
        {
            free(buf);
            return trigger_async_send(req->handle, req);
        }
        return ESP_OK;
    }

esp_err_t async_rest_handler(httpd_req_t *req)
{
    struct async_resp_arg *resp_arg = malloc(sizeof(struct async_resp_arg));
    CHECK_MALLOC(resp_arg);

    resp_arg->body = NULL;
    resp_arg->body_len = 0;
    resp_arg->hd = req->handle;
    resp_arg->fd = httpd_req_to_sockfd(req);
    resp_arg->uri = strdup(req->uri);
    resp_arg->method = req->method;

    if (resp_arg->fd < 0)
        return ESP_FAIL;

    copy_post_data(req, resp_arg);

    httpd_queue_work(req->handle, get_rest_work_function(req), resp_arg);
    return ESP_OK;
}

esp_err_t async_get_handler(httpd_req_t *req)
{
    char filepath[256];
    char *base_path = "/storage";
    FILE *fd = NULL;
    struct stat file_stat;

    const char *filename = get_path_from_uri(filepath, base_path, req->uri, sizeof(filepath));

    if (!filename)
    {
        ESP_LOGE(TAG, "Filename is too long");
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Filename too long");
        return ESP_FAIL;
    }

    if (strcmp(filename, "/") == 0 || strlen(filename) == 0)
    {
        filename = "/index.html";
    }

    /* If URI is "/", send the default index file */
    snprintf(filepath, sizeof(filepath), "/storage%s", filename);
    ESP_LOGI(TAG, "Requested file : %s", filepath);

    /* Check if file exists */
    if (stat(filepath, &file_stat) == -1)
    {
        /* If file not present on SPIFFS check if URI
         * corresponds to one of the hardcoded paths */
        ESP_LOGE(TAG, "Failed to stat file : %s", filepath);
        /* Respond with 404 Not Found */
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "File does not exist");
        return ESP_FAIL;
    }

    fd = fopen(filepath, "rb");
    if (!fd)
    {
        ESP_LOGE(TAG, "Failed to read existing file : %s", filepath);
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to read existing file");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Sending file : %s (%ld bytes)...", filename, file_stat.st_size);

    // Read first two bytes to check for gzip magic
    unsigned char magic[2];
    size_t read_bytes = fread(magic, 1, 2, fd);
    rewind(fd);

    if (read_bytes == 2 && magic[0] == 0x1f && magic[1] == 0x8b)
    {
        httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    }

    httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400, public");
    set_content_type_from_file(req, filename);

    /* Retrieve the pointer to scratch buffer for temporary storage */
    // char *chunk = ((struct file_server_data *)req->user_ctx)->scratch;
    char *chunk = malloc(SCRATCH_BUFSIZE);
    CHECK_MALLOC(chunk);

    size_t chunksize;
    do
    {
        /* Read file in chunks into the scratch buffer */
        chunksize = fread(chunk, 1, SCRATCH_BUFSIZE, fd);

        if (chunksize > 0)
        {
            /* Send the buffer contents as HTTP response chunk */
            if (httpd_resp_send_chunk(req, chunk, chunksize) != ESP_OK)
            {
                fclose(fd);
                ESP_LOGE(TAG, "File sending failed!");
                /* Abort sending file */
                httpd_resp_sendstr_chunk(req, NULL);
                /* Respond with 500 Internal Server Error */
                httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to send file");
                return ESP_FAIL;
            }
        }

        /* Keep looping till the whole file is sent */
    } while (chunksize != 0);

    /* Close file after sending complete */
    fclose(fd);
    free(chunk);

    ESP_LOGI(TAG, "File sending complete");

    /* Respond with an empty chunk to signal HTTP response completion */
    httpd_resp_send_chunk(req, NULL, 0);
    return ESP_OK;
}

void copy_post_data(httpd_req_t *req, async_resp_arg_t *resp_arg)
{
    const char *method = extract_api_method(resp_arg->uri);
    bool is_ota = (method && strcmp(method, UPLOAD_FIRMWARE) == 0);

    if (req->method != HTTP_POST || req->content_len == 0) {
        return;
    }

    if (is_ota) {
        // OTA streaming z POST body
        esp_ota_handle_t update_handle = 0;
        const esp_partition_t *update_partition = esp_ota_get_next_update_partition(NULL);
        ESP_LOGI(TAG, "OTA: writing to partition subtype %d at offset 0x%x",
                 update_partition->subtype, update_partition->address);

        esp_err_t err = esp_ota_begin(update_partition, OTA_SIZE_UNKNOWN, &update_handle);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_ota_begin failed (%s)", esp_err_to_name(err));
            return;
        }

        int total = 0;
        int binary_written = 0;
        char chunk[4096];
        bool binary_started = false;
        
        while (total < req->content_len) {
            int to_read = MIN((int)sizeof(chunk), req->content_len - total);
            int r = httpd_req_recv(req, chunk, to_read);
            if (r <= 0) {
                if (r == HTTPD_SOCK_ERR_TIMEOUT) {
                    ESP_LOGW(TAG, "OTA recv timeout, retry");
                    continue;
                }
                ESP_LOGE(TAG, "OTA recv error (%d)", r);
                esp_ota_abort(update_handle);
                return;
            }
            total += r;

            // Find ESP32 binary magic byte (0xE9) at the start
            int write_offset = 0;
            if (!binary_started) {
                for (int i = 0; i < r; i++) {
                    if ((uint8_t)chunk[i] == 0xE9) {
                        ESP_LOGI(TAG, "Found binary start at offset %d", total - r + i);
                        binary_started = true;
                        write_offset = i;
                        break;
                    }
                }
                if (!binary_started) {
                    ESP_LOGW(TAG, "Magic byte not found yet, skipping chunk");
                    continue;
                }
            }

            int write_len = r - write_offset;
            err = esp_ota_write(update_handle, chunk + write_offset, write_len);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "esp_ota_write failed (%s)", esp_err_to_name(err));
                esp_ota_abort(update_handle);
                return;
            }
            binary_written += write_len;
        }
        
        ESP_LOGI(TAG, "OTA received %d bytes total, wrote %d bytes binary", total, binary_written);

        err = esp_ota_end(update_handle);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_ota_end failed (%s)", esp_err_to_name(err));
            return;
        }

        err = esp_ota_set_boot_partition(update_partition);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_ota_set_boot_partition failed (%s)", esp_err_to_name(err));
            return;
        }

        rest_ok_with_content("{\"status\":\"ok\",\"message\":\"Firmware updated, restarting...\"}", resp_arg);  

        // Restart po wysłaniu odpowiedzi
        vTaskDelay(1000 / portTICK_PERIOD_MS);
            esp_restart();

        return;
    }

    // Domyślnie: skopiuj body dla innych POST (JSON)
    resp_arg->body = malloc(req->content_len + 1);
    CHECK_MALLOC(resp_arg->body);
    int received = 0;
    while (received < req->content_len) {
        int to_read = MIN(1024, req->content_len - received);
        int r = httpd_req_recv(req, resp_arg->body + received, to_read);
        if (r <= 0) {
            if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
            break;
        }
        received += r;
    }
    resp_arg->body[received] = '\0';
    resp_arg->body_len = received;
}

esp_err_t set_content_type_from_file(httpd_req_t *req, const char *filename)
{
    if (IS_FILE_EXT(filename, ".pdf"))
    {
        return httpd_resp_set_type(req, "application/pdf");
    }
    else if (IS_FILE_EXT(filename, ".html"))
    {
        return httpd_resp_set_type(req, "text/html");
    }
    else if (IS_FILE_EXT(filename, ".jpeg"))
    {
        return httpd_resp_set_type(req, "image/jpeg");
    }
    else if (IS_FILE_EXT(filename, ".png"))
    {
        return httpd_resp_set_type(req, "image/png");
    }
    else if (IS_FILE_EXT(filename, ".ico"))
    {
        return httpd_resp_set_type(req, "image/x-icon");
    }

    return httpd_resp_set_type(req, "text/plain");
}

static void close_async_resp_arg(async_resp_arg_t *resp_arg)
{
    if (resp_arg->body)
    {
        free(resp_arg->body);
        resp_arg->body = NULL;
    }
    httpd_sess_trigger_close(resp_arg->hd, resp_arg->fd);
    free(resp_arg);
}

static char *wifi_status_to_json(void)
{
    cJSON *root = cJSON_CreateObject();

    // status (0=disconnected, 1=connected)
    int status = 0;

    // Pobierz info o połączeniu STA
    wifi_ap_record_t ap_info = {0};
    esp_err_t err = esp_wifi_sta_get_ap_info(&ap_info);
    if (err == ESP_OK)
    {
        status = 1;
    }

    uint8_t mac[6] = {0};
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    char mac_str[18];
    snprintf(mac_str, sizeof(mac_str),
             "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    char ip_str[16] = "";
    char mask_str[16] = "";
    char gw_str[16] = "";
    char dns1_str[16] = "";
    char dns2_str[16] = "";

    if (sta)
    {
        esp_netif_ip_info_t ipi;
        if (esp_netif_get_ip_info(sta, &ipi) == ESP_OK)
        {
            ip4addr_ntoa_r((const ip4_addr_t *)&ipi.ip, ip_str, sizeof(ip_str));
            ip4addr_ntoa_r((const ip4_addr_t *)&ipi.netmask, mask_str, sizeof(mask_str));
            ip4addr_ntoa_r((const ip4_addr_t *)&ipi.gw, gw_str, sizeof(gw_str));
        }

        esp_netif_dns_info_t dns;
        if (esp_netif_get_dns_info(sta, ESP_NETIF_DNS_MAIN, &dns) == ESP_OK &&
            dns.ip.type == IPADDR_TYPE_V4)
        {
            ip4addr_ntoa_r((const ip4_addr_t *)&dns.ip.u_addr.ip4, dns1_str, sizeof(dns1_str));
        }
        if (esp_netif_get_dns_info(sta, ESP_NETIF_DNS_BACKUP, &dns) == ESP_OK &&
            dns.ip.type == IPADDR_TYPE_V4)
        {
            ip4addr_ntoa_r((const ip4_addr_t *)&dns.ip.u_addr.ip4, dns2_str, sizeof(dns2_str));
        }
    }

    cJSON_AddNumberToObject(root, "status", status);
    cJSON_AddStringToObject(root, "local_ip", ip_str);
    cJSON_AddStringToObject(root, "mac_address", mac_str);

    if (status == 1)
    {
        cJSON_AddNumberToObject(root, "rssi", ap_info.rssi);
        cJSON_AddStringToObject(root, "ssid", (char *)ap_info.ssid);

        char bssid_str[18];
        snprintf(bssid_str, sizeof(bssid_str),
                 "%02x:%02x:%02x:%02x:%02x:%02x",
                 ap_info.bssid[0], ap_info.bssid[1], ap_info.bssid[2],
                 ap_info.bssid[3], ap_info.bssid[4], ap_info.bssid[5]);
        cJSON_AddStringToObject(root, "bssid", bssid_str);
        cJSON_AddNumberToObject(root, "channel", ap_info.primary);
    }
    else
    {
        cJSON_AddNumberToObject(root, "rssi", 0);
        cJSON_AddStringToObject(root, "ssid", "");
        cJSON_AddStringToObject(root, "bssid", "");
        cJSON_AddNumberToObject(root, "channel", 0);
    }

    cJSON_AddStringToObject(root, "subnet_mask", mask_str);
    cJSON_AddStringToObject(root, "gateway_ip", gw_str);
    cJSON_AddStringToObject(root, "dns_ip_1", dns1_str);
    cJSON_AddStringToObject(root, "dns_ip_2", dns2_str);

    char *json_str = cJSON_Print(root);
    cJSON_Delete(root);
    return json_str;
}

static char *esp_status_to_json(void)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "esp_platform", "esp32");

    size_t max_alloc_heap = heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT);
    size_t free_heap = heap_caps_get_free_size(MALLOC_CAP_DEFAULT);
    int heap_fragmentation = 100 - (max_alloc_heap * 100 / MAX(free_heap, 1));
    int cpu_freq_mhz = esp_clk_cpu_freq() / 1000000;

    size_t fs_total = 0, fs_used = 0;
    esp_spiffs_info(NULL, &fs_total, &fs_used);

    uint32_t flash_chip_size = 0;
    esp_flash_get_size(NULL, &flash_chip_size); // NULL = domyślny chip

    const esp_partition_t *app_partition = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, NULL);
    uint32_t sketch_size = app_partition ? app_partition->size : 0;

    uint32_t free_sketch_space = flash_chip_size > sketch_size ? flash_chip_size - sketch_size : 0;

    char sdk_version[32] = {0};
    const char *version = esp_get_idf_version();
    strncpy(sdk_version, version, sizeof(sdk_version) - 1);
    float cpu_usage = 0.0;

#if (configGENERATE_RUN_TIME_STATS == 1)
    // Get number of tasks
    UBaseType_t task_count = uxTaskGetNumberOfTasks();

    // Allocate buffer for task stats
    TaskStatus_t *task_array = malloc(task_count * sizeof(TaskStatus_t));
    CHECK_MALLOC(task_array);
    if (task_array != NULL)
    {
        uint32_t total_runtime;

        // Get task statistics
        task_count = uxTaskGetSystemState(task_array, task_count, &total_runtime);

        if (total_runtime > 0)
        {
            uint32_t idle_runtime = 0;

            // Find IDLE tasks and sum their runtime
            for (int i = 0; i < task_count; i++)
            {
                if (strstr(pcTaskGetName(task_array[i].xHandle), "IDLE") != NULL)
                {
                    idle_runtime += task_array[i].ulRunTimeCounter;
                }
            }

            // Calculate CPU usage percentage
            cpu_usage = 100.0f - ((float)idle_runtime / (float)total_runtime * 100.0f);
            if (cpu_usage < 0)
                cpu_usage = 0;
            if (cpu_usage > 100)
                cpu_usage = 100;
        }

        free(task_array);
    }
#else
    cpu_usage = -1; // Stats disabled
#endif

    cJSON_AddNumberToObject(root, "max_alloc_heap", max_alloc_heap);
    cJSON_AddNumberToObject(root, "heap_fragmentation", heap_fragmentation);
    cJSON_AddNumberToObject(root, "cpu_freq_mhz", cpu_freq_mhz);
    cJSON_AddNumberToObject(root, "free_heap", free_heap);
    cJSON_AddNumberToObject(root, "sketch_size", sketch_size);
    cJSON_AddNumberToObject(root, "free_sketch_space", free_sketch_space);
    cJSON_AddStringToObject(root, "sdk_version", sdk_version);
    cJSON_AddNumberToObject(root, "flash_chip_size", flash_chip_size);
    cJSON_AddNumberToObject(root, "fs_total", fs_total);
    cJSON_AddNumberToObject(root, "fs_used", fs_used);
    cJSON_AddNumberToObject(root, "cpu_usage", (double)cpu_usage);

    char *json_str = cJSON_Print(root);
    cJSON_Delete(root);
    return json_str;
}
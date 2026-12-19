#include <stdlib.h>
#include "httpd.h"

static const char *TAG = "httpd_server";

httpd_handle_t hd;

static const httpd_uri_t basic_handlers[] = {
    {.uri = "/ws/lightState",
     .method = HTTP_GET,
     .handler = handle_ws_req,
     .is_websocket = true,
     .user_ctx = NULL},
    {.uri = "/rest/*",
     .method = HTTP_GET,
     .handler = async_rest_handler,
     .user_ctx = NULL},
    {.uri = "/rest/*",
     .method = HTTP_POST,
     .handler = async_rest_handler,
     .user_ctx = NULL},

    // Upload firmware handler is disabled for now
    //  {.uri = "/upload/*",
    //  .method = HTTP_POST,
    //  .handler = async_upload_handler,
    //  .user_ctx = NULL},
    {.uri = "/*",
     .method = HTTP_GET,
     .handler = async_get_handler,
     .user_ctx = NULL}
    
    };

static const int basic_handlers_no = sizeof(basic_handlers) / sizeof(httpd_uri_t);

static void register_basic_handlers(void)
{
    int i;
    ESP_LOGI(TAG, "Registering basic handlers");
    ESP_LOGI(TAG, "No of handlers = %d", basic_handlers_no);

    for (i = 0; i < basic_handlers_no; i++)
    {
        if (httpd_register_uri_handler(hd, &basic_handlers[i]) != ESP_OK)
        {
            ESP_LOGW(TAG, "register uri failed for %d", i);
            return;
        }
    }
    ESP_LOGI(TAG, "Success");
}

void start_server(void)
{
    if (hd != NULL)
    {
        ESP_LOGI(TAG, "HTTPD Server already running");
        return;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    config.server_port = 80;
    config.uri_match_fn = httpd_uri_match_wildcard;
    config.stack_size = 8192;  // Increase HTTP server task stack

    /* This check should be a part of http_server */
    config.max_open_sockets = (CONFIG_LWIP_MAX_SOCKETS - 3);

    if (httpd_start(&hd, &config) == ESP_OK)
    {
        register_basic_handlers();

        ESP_LOGI(TAG, "Started HTTP server on port: '%d'", config.server_port);
        ESP_LOGI(TAG, "Max URI handlers: '%d'", config.max_uri_handlers);
        ESP_LOGI(TAG, "Max Open Sessions: '%d'", config.max_open_sockets);
        ESP_LOGI(TAG, "Max Header Length: '%d'", CONFIG_HTTPD_MAX_REQ_HDR_LEN);
        ESP_LOGI(TAG, "Max URI Length: '%d'", CONFIG_HTTPD_MAX_URI_LEN);
    }
}

void stop_server(void)
{
    if (hd != NULL)
    {
        httpd_stop(hd);
        hd = NULL;
        ESP_LOGI(TAG, "HTTPD Stop Server");
    }
}

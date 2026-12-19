#pragma once

#include <esp_err.h>
#include <esp_http_server.h>
#include <stdbool.h>

#include <esp_log.h>
#include <esp_system.h>
#include <esp_http_server.h>
#include <sys/stat.h>
#include "esp_check.h"
#include "handlers.h"

#ifdef __cplusplus
extern "C"
{
#endif
    // Start the HTTP server and return the server handle
    void start_server(void);

    // Stop the HTTP server
    void stop_server(void);

#ifdef __cplusplus
}
#endif

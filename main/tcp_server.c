#include "tcp_server.h"
#include "system_setup.h"

#include "tcp_server.h"
#include "system_setup.h"
#include "driver/gpio.h" // Add GPIO driver for RS485 enable

static const char *TAG = "tcp_proxy";

// Globalne zmienne
QueueHandle_t channel_queue;

static SemaphoreHandle_t g_rs232_mutex = NULL;
static rs232_settings_t *settings = NULL;

static QueueHandle_t rx_frame_queue; // TCP -> RS232
static QueueHandle_t tx_frame_queue; // RS232 -> TCP Response

const int baud_rates[6] = {4800, 9600, 19200, 38400, 57600, 115200};

#if CONFIG_IDF_TARGET_ESP32S3
const int pins[3][2] = {
    {GPIO_NUM_43, GPIO_NUM_44}, // TX, RX for UART0
    {GPIO_NUM_17, GPIO_NUM_18}, // TX, RX for UART1
    {GPIO_NUM_19, GPIO_NUM_20}, // TX, RX for UART2
};
#elif CONFIG_IDF_TARGET_ESP32
const int pins[3][2] = {
    {GPIO_NUM_1, GPIO_NUM_3}, // TX, RX for UART0
    {GPIO_NUM_10, GPIO_NUM_9},   // TX, RX for UART1
    {GPIO_NUM_17, GPIO_NUM_16},  // TX, RX for UART2
};
#else
#error "Unsupported target. Please define pins for your ESP32 variant."
#endif

static client_ctx_t client_pool[MAX_CLIENTS];
static bool client_used[MAX_CLIENTS];

// Forward declarations
static void init_uart_timeout(void);
static esp_err_t init_uart_rs232(void);
static esp_err_t socket_send_frame(client_ctx_t *ctx, const uint8_t *data, size_t len);
static size_t serialize_frame_to_buffer(const protocol_frame_t *frame, uint8_t *buffer, unsigned int buffer_size);
static void tcp_sender_task(void *arg);
static void rs232_proxy_task(void *arg);
static void tcp_receiver_task(void *arg);

static client_ctx_t *alloc_client_ctx(void)
{
    for (int i = 0; i < MAX_CLIENTS; ++i)
    {
        if (!client_used[i])
        {
            client_used[i] = true;
            memset(&client_pool[i], 0, sizeof(client_ctx_t));
            return &client_pool[i];
        }
    }
    return NULL; // No available client context
}

static void free_client_ctx(client_ctx_t *ctx)
{
    int idx = ctx - client_pool;
    if (idx >= 0 && idx < MAX_CLIENTS)
    {
        client_used[idx] = false;
    }
}

static bool parse_protocol_frame(const uint8_t *data, size_t len, protocol_frame_t *frame)
{
    // ADU normalnie przekopiujemy w calosci, pozniej przeliczymy sume kontrolna iwyslemy przez rs232
    if (len < 10)
    {
        return false;
    }

    // 6 baits header TCP
    frame->tid = (data[0] << 8) | data[1];
    frame->length = (data[4] << 8) | data[5];

    // Protocol ID equals 0
    if (((data[2] << 8) | data[3]) != 0x0000)
    {
        return false;
    }

    // Check length
    if (len != frame->length + MBAP_SIZE)
    {
        return false;
    }

    // Copy ADU data
    if (frame->length > 0 && frame->length <= MAX_DATA_LENGTH)
    {
        memcpy(frame->adu_data, data + MBAP_SIZE, frame->length);
    }

    return true;
}

static size_t serialize_frame_to_buffer(const protocol_frame_t *frame, uint8_t *buffer, unsigned int buffer_size)
{
    size_t required_size = 6 + frame->length;
    if (buffer_size < required_size)
    {
        ESP_LOGE(TAG, "Buffer too small: %d bytes required, %d available", required_size, buffer_size);
        return 0;
    }

    size_t pos = 0;

    buffer[pos++] = (frame->tid >> 8) & 0xFF;
    buffer[pos++] = frame->tid & 0xFF;
    buffer[pos++] = 0x00;
    buffer[pos++] = 0x00;
    buffer[pos++] = (frame->length >> 8) & 0xFF;
    buffer[pos++] = frame->length & 0xFF;

    memcpy(buffer + pos, frame->adu_data, frame->length);
    return pos + frame->length;
}

static void get_uart_settings()
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("rs232", NVS_READONLY, &nvs);
    if (settings == NULL)
    {
        settings = malloc(sizeof(rs232_settings_t));
        CHECK_MALLOC(settings);
    }

    // Default values
    settings->chip_id = 2;
    settings->enable_gpio = -1; // No GPIO
    settings->mode = 0;         // MODBUS_TCP
    settings->baud_rate = 9600;
    settings->data_bits = 3;    // 8 bits
    settings->stop_bits = 1;    // 1 stop bit
    settings->parity = 0;       // NONE
    settings->flow_control = 0; // DISABLE

    if (err == ESP_OK)
    {
        uint8_t baud = 1;
        nvs_get_u8(nvs, "baudRate", &baud);
        settings->baud_rate = baud_rates[baud];

        nvs_get_u8(nvs, "dataBits", &settings->data_bits);
        nvs_get_u8(nvs, "stopBits", &settings->stop_bits);
        nvs_get_u8(nvs, "parity", &settings->parity);
        nvs_get_u8(nvs, "chipId", &settings->chip_id);
        nvs_get_u8(nvs, "enableGpio", &settings->enable_gpio);
        nvs_get_u8(nvs, "flowControl", &settings->flow_control);
        uint8_t modbus_mode = TCP;
        nvs_get_u8(nvs, "modbusMode", &modbus_mode);
        settings->mode = modbus_mode;
        nvs_close(nvs);

        ESP_LOGI(TAG, "RS232 Settings: chip_id=%u, gpio=%u, mode=%u, baud=%u, data_bits=%u, stop_bits=%u, parity=%u, flow_control=%u",
                 settings->chip_id,
                 settings->enable_gpio,
                 settings->mode,
                 settings->baud_rate,
                 settings->data_bits,
                 settings->stop_bits,
                 settings->parity,
                 settings->flow_control);
    }
}

static void init_uart_timeout(void)
{
    // TOFO: dostosowac timeout do baudrate z ustawien
    uint32_t byte_time_us = (UART_BITS_PER_BYTE * 1000000UL) / settings->baud_rate;
    uint32_t frame_time_us = byte_time_us * MODBUS_MAX_FRAME_SIZE;
    uint32_t timeout_us = (uint32_t)(frame_time_us * TIMEOUT_MULTIPLIER);
    uint32_t timeout_ms = (timeout_us + 999) / 1000;

    if (timeout_ms < MIN_TIMEOUT_MS)
    {
        timeout_ms = MIN_TIMEOUT_MS;
    }
    else if (timeout_ms > MAX_TIMEOUT_MS)
    {
        timeout_ms = MAX_TIMEOUT_MS;
    }

    settings->rx_timeout = pdMS_TO_TICKS(timeout_ms);

    ESP_LOGI(TAG, "UART response timeout initialized: %u ms (baud=%d, max_frame=%d)",
             timeout_ms, settings->baud_rate, MODBUS_MAX_FRAME_SIZE);
}

static esp_err_t init_uart_rs232(void)
{
    // initialize RS232 mutex & UART
    if (g_rs232_mutex == NULL)
    {
        g_rs232_mutex = xSemaphoreCreateMutex();
        if (g_rs232_mutex == NULL)
        {
            ESP_LOGE(TAG, "Failed to create RS232 mutex");
            return ESP_ERR_NO_MEM;
        }
    }

    get_uart_settings();

    // Configure enable GPIO for RS485/Max485 if valid
    if (settings->enable_gpio > 0 && settings->enable_gpio < 40)
    {
        gpio_config_t io_conf = {
            .pin_bit_mask = 1ULL << settings->enable_gpio,
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE};

        gpio_config(&io_conf);
        gpio_set_level(settings->enable_gpio, 0); // Default: receiver mode
        ESP_LOGI(TAG, "RS485 enable GPIO configured: GPIO%d", settings->enable_gpio);
    }

    uart_config_t uart_config = {
        .baud_rate = (int)settings->baud_rate,
        .data_bits = settings->data_bits,
        .parity = settings->parity,
        .stop_bits = settings->stop_bits,
        .flow_ctrl = settings->flow_control,
        .source_clk = UART_SOURCE_CLK,
    };

    esp_err_t ret = uart_driver_install(settings->chip_id, UART_BUF_SIZE * 2, 0, 0, NULL, 0);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to install UART driver: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = uart_param_config(settings->chip_id, &uart_config);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to configure UART parameters: %s", esp_err_to_name(ret));
        uart_driver_delete(settings->chip_id);
        return ret;
    }

    ret = uart_set_pin(settings->chip_id,
                       pins[settings->chip_id][TX_PIN_IDX],
                       pins[settings->chip_id][RX_PIN_IDX],
                       UART_RTS_PIN,
                       UART_CTS_PIN);

    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to set UART pins: %s", esp_err_to_name(ret));
        uart_driver_delete(settings->chip_id);
        return ret;
    }

    init_uart_timeout();

    ESP_LOGI(TAG, "UART initialized successfully on pins TX:%d RX:%d",
             pins[settings->chip_id][TX_PIN_IDX], pins[settings->chip_id][RX_PIN_IDX]);

    return ESP_OK;
}

static esp_err_t socket_send_frame(client_ctx_t *ctx, const uint8_t *data, size_t len)
{
    int sent = 0;
    while (sent < len)
    {
        int s = send(ctx->sock, data + sent, len - sent, 0);
        if (s < 0)
        {
            ESP_LOGE(TAG, "Send error: %d", errno);
            return ESP_FAIL;
        }
        sent += s;
    }
    return ESP_OK;
}

static int uart_send_frame(const uint8_t *rtu_tx_buffer, uint8_t *rtu_rx_buffer, size_t *buf_len)
{
    // zakładamy locka na czas wysyłki i odbioru
    if (xSemaphoreTake(g_rs232_mutex, pdMS_TO_TICKS(DEFAULT_TIMEOUT)) != pdTRUE)
    {
        ESP_LOGW(TAG, "Failed to acquire RS232 mutex");
        return MODBUS_EXCEPTION_GATEWAY_TARGET_FAILED;
    }

    uart_flush_input(settings->chip_id);

    if (*buf_len == 0)
    {
        xSemaphoreGive(g_rs232_mutex);
        return MODBUS_EXCEPTION_GATEWAY_TARGET_FAILED;
    }

    ESP_LOG_BUFFER_HEXDUMP("RS232", rtu_tx_buffer, *buf_len, ESP_LOG_INFO);

    // RS485/Max485: Set enable GPIO high before sending (transmit mode)
    if (is_enable_gpio_active(settings->enable_gpio))
    {
        gpio_set_level(settings->enable_gpio, 1);
    }

    int sent = uart_write_bytes(settings->chip_id, rtu_tx_buffer, *buf_len);

    // Set enable GPIO low (receiver mode)
    if (is_enable_gpio_active(settings->enable_gpio))
    {
        gpio_set_level(settings->enable_gpio, 0);
    }

    if (sent != *buf_len)
    {
        ESP_LOGE(TAG, "UART send failed: %d of %zu bytes", sent, *buf_len);
        xSemaphoreGive(g_rs232_mutex);
        return MODBUS_EXCEPTION_GATEWAY_TARGET_FAILED;
    }

    uart_wait_tx_done(settings->chip_id, settings->rx_timeout);

    if (rtu_rx_buffer != NULL) // jesli bufor rx null nie interesuje nas odpowiedz
    {
        size_t received = uart_read_bytes(settings->chip_id,
                                          rtu_rx_buffer,
                                          UART_BUF_SIZE,
                                          settings->rx_timeout);

        ESP_LOG_BUFFER_HEXDUMP("RS232", rtu_rx_buffer, received, ESP_LOG_INFO);

        if (received < MODBUS_RTU_MIN_FRAME_SIZE)
        {
            ESP_LOGW(TAG, "Failed to receive valid response: got %d bytes", received);
            xSemaphoreGive(g_rs232_mutex);
            return MODBUS_EXCEPTION_GATEWAY_PATH_UNAVAIL;
        }

        *buf_len = received;
        ESP_LOGI(TAG, "Received RTU response (%d bytes)", received);
    }

    xSemaphoreGive(g_rs232_mutex); // zwolnienie locka
    return 0;
}

static void send_modbus_write_register(uint8_t func_code, uint16_t reg_addr, uint16_t value, uint8_t *tx_buffer, uint8_t *rx_buffer, size_t *len)
{
    tx_buffer[0] = 0x14;
    tx_buffer[1] = func_code;
    tx_buffer[2] = (reg_addr >> 8) & 0xFF;
    tx_buffer[3] = reg_addr & 0xFF;
    tx_buffer[4] = (value >> 8) & 0xFF;
    tx_buffer[5] = value & 0xFF;
    uint16_t crc = modbus_calculate_crc16(tx_buffer, 6);
    tx_buffer[6] = crc & 0xFF;
    tx_buffer[7] = (crc >> 8) & 0xFF;

    uart_send_frame(tx_buffer, rx_buffer, len);
}

void channel_worker_task(void *arg)
{
    channel_request_t req;
    size_t len = 8;
    uint8_t *tx_buffer = malloc(len);
    uint8_t *rx_buffer = malloc(MAX_BUF_SIZE);
    CHECK_MALLOC(tx_buffer);
    CHECK_MALLOC(rx_buffer);

    ESP_LOGI("CHANNEL", "Channel task task started");

    while (1)
    {
        if (xQueueReceive(channel_queue, &req, portMAX_DELAY) == pdTRUE)
        {
            ESP_LOGI("CHANNEL", "Channel: %d, Time: %d, Dir: %d", req.channel, req.duration, req.direction);

            // Ustaw czas dla kanału
            send_modbus_write_register(
                0x06,        // write single register
                req.channel, // register address
                req.duration,      // wartość (przykład: 300 dec)
                tx_buffer, rx_buffer, &len);

            // Ustaw kierunek
            send_modbus_write_register(
                0x05,                                 // write single register
                req.channel,                          // register address
                req.direction == 1 ? 0xFF00 : 0x0000, // wartość
                tx_buffer, rx_buffer, &len);
        }
    }

    vTaskDelete(NULL);
}

static void tcp_sender_task(void *arg)
{
    client_ctx_t *ctx;
    ESP_LOGI(TAG, "Response task started");

    uint8_t *response_buffer = malloc(MAX_BUF_SIZE);
    CHECK_MALLOC(response_buffer);

    while (1)
    {
        if (xQueueReceive(tx_frame_queue, &ctx, pdMS_TO_TICKS(5000)) == pdTRUE)
        {
            protocol_frame_t frame = ctx->frame;
            ESP_LOGI(TAG, "Sending frame TID=0x%04X", frame.tid);
            size_t data_legth = frame.length;

            if (settings->mode == RTU_OVER_TCP)
            {
                // In RTU over TCP mode, only forward the frame
                socket_send_frame(ctx, frame.adu_data, data_legth);
                continue;
            }

            data_legth = serialize_frame_to_buffer(&frame, response_buffer, MAX_BUF_SIZE);
            socket_send_frame(ctx, response_buffer, data_legth);
        }
    }

    free(response_buffer);
}

static void rs232_proxy_task(void *arg)
{
    ESP_LOGI(TAG, "RS232 proxy task started");

    client_ctx_t *ctx;
    uint8_t *rtu_tx_buffer = malloc(UART_BUF_SIZE);
    uint8_t *rtu_rx_buffer = malloc(UART_BUF_SIZE);
    CHECK_MALLOC(rtu_tx_buffer);
    CHECK_MALLOC(rtu_rx_buffer);

    while (1)
    {
        if (xQueueReceive(rx_frame_queue, &ctx, pdMS_TO_TICKS(5000)) == pdTRUE)
        {
            ESP_LOGI(TAG, "Processing TCP frame TID=0x%04X -> RTU", ctx->frame.tid);

            size_t rtu_len = ctx->frame.length;

            // przygotowanie bufora rx
            if (settings->mode == TCP)
            {
                // Convert TCP to RTU
                rtu_len = modbus_tcp_to_rtu(&ctx->frame, rtu_tx_buffer, UART_BUF_SIZE);
            }
            else
            {
                memcpy(rtu_tx_buffer, ctx->frame.adu_data, ctx->frame.length);
            }

            if (rtu_len == 0)
            {
                ESP_LOGE(TAG, "Failed to convert TCP to RTU for TID=0x%04X", ctx->frame.tid);
                modbus_create_error_response(&ctx->frame, MODBUS_EXCEPTION_GATEWAY_TARGET_FAILED, &ctx->frame);
                goto send;
            }

            // wysylka i odbior rs232
            int ret = uart_send_frame(rtu_tx_buffer, rtu_rx_buffer, &rtu_len);

            if (ret != 0)
            {
                ESP_LOGE(TAG, "RS232 transaction failed for TID=0x%04X (code %d)", ctx->frame.tid, ret);
                modbus_create_error_response(&ctx->frame, (uint8_t)ret, &ctx->frame);
                goto send;
            }

            if (rtu_rx_buffer[0] != ctx->frame.adu_data[0])
            {
                ESP_LOGE(TAG, "SID mismatch: expected 0x%02X, got 0x%02X",
                         ctx->frame.adu_data[0], rtu_rx_buffer[0]);
                modbus_create_error_response(&ctx->frame, MODBUS_EXCEPTION_GATEWAY_TARGET_FAILED, &ctx->frame);
                goto send;
            }

            // if ok wysylamy odpowiedz do klienta tcp
            if (settings->mode == TCP)
            {
                // Convert RTU back to TCP
                if (modbus_rtu_to_tcp(rtu_rx_buffer, rtu_len, &ctx->frame, ctx->frame.tid) != ESP_OK)
                {
                    ESP_LOGW(TAG, "Failed to convert RTU response to TCP");
                    modbus_create_error_response(&ctx->frame, MODBUS_EXCEPTION_GATEWAY_TARGET_FAILED, &ctx->frame);
                    goto send;
                }
            }
            else if (settings->mode == RTU_OVER_TCP)
            {
                ctx->frame.length = rtu_len;
                memcpy(ctx->frame.adu_data, rtu_rx_buffer, rtu_len);
            }

        send:
            xQueueSend(tx_frame_queue, &ctx, pdMS_TO_TICKS(DEFAULT_TIMEOUT));
        }
    }

    free(rtu_tx_buffer);
    free(rtu_rx_buffer);
    vTaskDelete(NULL);
}

// Obiór danych od klienta TCP
static void tcp_receiver_task(void *arg)
{
    client_ctx_t *ctx = (client_ctx_t *)arg;
    uint8_t *buf = malloc(MAX_BUF_SIZE);

    if (!buf)
        goto clean;

    // Main TCP client receiver loop
    while (1)
    {
        ctx->rx_len = 0;
        int r = recv(ctx->sock, buf, MAX_BUF_SIZE, 0);
        if (r > 0)
        {
            ESP_LOG_BUFFER_HEX("TCP Rx", buf, r);

            if (ctx->rx_len + r <= MAX_BUF_SIZE)
            {
                memcpy(ctx->rx_buffer + ctx->rx_len, buf, r);
                ctx->rx_len += r;
            }
            else
            {
                ESP_LOGW(TAG, "Buffer overflow, resetting");
                continue;
            }

            if (settings->mode == RTU_OVER_TCP)
            {
                // W trybie RTU over TCP nie parsujemy ramek, tylko przesylamy dalej
                ctx->frame.tid = 0; // TID nie jest uzywany w RTU
                ctx->frame.length = ctx->rx_len;
                memcpy(ctx->frame.adu_data, ctx->rx_buffer, ctx->rx_len);
            }
            else
            {
                parse_protocol_frame(ctx->rx_buffer, ctx->rx_len, &ctx->frame);
            }

            if (xQueueSend(rx_frame_queue, &ctx, 0) != pdTRUE)
            {
                ESP_LOGW(TAG, "RX queue full, frame dropped");
            }
            continue;
        }
        else if (r == 0)
        {
            ESP_LOGI(TAG, "Client disconnected");
            break;
        }
        else
        {
            ESP_LOGW(TAG, "recv error errno=%d", errno);
            break;
        }
    }

clean:
    if (buf)
        free(buf);

    shutdown(ctx->sock, SHUT_RDWR);
    close(ctx->sock);

    // Zwolnij kontekst dopiero po zamknięciu gniazda
    free_client_ctx(ctx);

    ESP_LOGI(TAG, "Client task ended");
    vTaskDelete(NULL);
}

void proxy_server_main_loop(void)
{
    int listen_sock = -1;
    TaskHandle_t processor_handle = NULL;
    TaskHandle_t response_handle = NULL;

    rx_frame_queue = xQueueCreate(QUEUE_SIZE, sizeof(client_ctx_t *));
    tx_frame_queue = xQueueCreate(QUEUE_SIZE, sizeof(client_ctx_t *));
    channel_queue = xQueueCreate(QUEUE_SIZE, sizeof(channel_request_t));

    if (xTaskCreate(rs232_proxy_task, NULL, 8192, NULL, 5, &processor_handle) != pdPASS)
        goto cleanup;

    if (xTaskCreate(tcp_sender_task, NULL, 8192, NULL, 5, &response_handle) != pdPASS)
        goto cleanup;

    if (xTaskCreate(channel_worker_task, NULL, 8192, NULL, 5, NULL) != pdPASS)
        goto cleanup;

    if (init_uart_rs232() != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to initialize UART, task exiting");
        goto cleanup;
    }

    listen_sock = socket(AF_INET6, SOCK_STREAM, IPPROTO_IP);
    if (listen_sock < 0)
        goto cleanup;

    int opt = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // Ustaw dual-stack (IPv4 i IPv6)
    opt = 0;
    setsockopt(listen_sock, IPPROTO_IPV6, IPV6_V6ONLY, &opt, sizeof(opt));

    struct sockaddr_in6 addr = {0};
    addr.sin6_family = AF_INET6;
    addr.sin6_addr = in6addr_any; // Akceptuj połączenia na wszystkich adresach IPv6 i IPv4
    addr.sin6_port = htons(TCP_PORT);

    if (bind(listen_sock, (struct sockaddr *)&addr, sizeof(addr)) != 0)
        goto cleanup;

    if (listen(listen_sock, MAX_CLIENTS) != 0)
        goto cleanup;

    ESP_LOGI(TAG, "Listening on port %d (IPv6/IPv4)", TCP_PORT);

    while (1)
    {
        client_ctx_t *ctx = alloc_client_ctx();
        if (!ctx)
        {
            vTaskDelay(pdMS_TO_TICKS(DEFAULT_TIMEOUT));
            continue;
        }

        socklen_t addr_len = sizeof(ctx->addr);
        ctx->sock = accept(listen_sock, (struct sockaddr *)&ctx->addr, &addr_len);

        if (ctx->sock < 0)
        {
            ESP_LOGW(TAG, "accept error errno=%d", errno);
            free_client_ctx(ctx);
            continue;
        }

        ESP_LOGI(TAG, "New client connected, socket=%d", ctx->sock);

        BaseType_t ret = xTaskCreate(tcp_receiver_task, "tcp_client", 8192, ctx, 5, NULL);
        if (ret != pdPASS)
        {
            ESP_LOGE(TAG, "Failed to create client task");
            shutdown(ctx->sock, SHUT_RDWR);
            close(ctx->sock);
            free_client_ctx(ctx);
        }
    }

cleanup:
    if (listen_sock > 0)
        close(listen_sock);

    if (processor_handle)
        vTaskDelete(processor_handle);

    if (response_handle)
        vTaskDelete(response_handle);

    vTaskDelete(NULL);
}

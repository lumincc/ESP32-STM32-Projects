#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "netif/ppp/ppp.h"
#include "netif/ppp/pppos.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define TAG "sim7670g-ppp"

#define UART_PORT UART_NUM_1
#define AT_LINE_MAX 128
#define RX_CHUNK 128
#define REDIAL_DELAY_MS 5000
#define DIAL_MIN_TIMEOUT_MS 10000

typedef enum {
    STATE_AT_INIT,
    STATE_DIAL,
    STATE_LINK_UP,
    STATE_DOWN,
} dial_state_t;

typedef struct {
    ppp_pcb *pcb;
    struct netif netif;
    uart_port_t port;
    volatile dial_state_t state;
    char line[AT_LINE_MAX];
} ppp_ctx_t;

typedef struct {
    const char *cmd;
    uint32_t delay_ms;
} at_cmd_t;

static ppp_ctx_t g_ctx;
static SemaphoreHandle_t link_down_sem;
static SemaphoreHandle_t rx_done_sem;
static volatile bool rx_active;
static TaskHandle_t rx_task_handle;

static bool at_send(const char *cmd, uint32_t timeout_ms, bool expect_connect);

static const at_cmd_t at_init_seq[] = {
    {"AT", 100},
    {"ATE0", 100},
    {"AT+CMEE=1", 100},
    {"AT+CSQ", 100},
    {"AT+COPS?", 100},
    {"AT+CGATT=1", 1000},
};

/* Program the PDP context (CID 1) with the configured APN before
 * attach, so the dial string uses it instead of a factory default. */
static bool at_configure_apn(void)
{
    char cmd[64];
    int n = snprintf(cmd, sizeof(cmd), "AT+CGDCONT=1,\"IP\",\"%s\"",
                     CONFIG_SIM7670G_APN);
    if (n <= 0 || (size_t)n >= sizeof(cmd)) {
        ESP_LOGE(TAG, "APN string too long");
        return false;
    }
    return at_send(cmd, CONFIG_SIM7670G_AT_TIMEOUT_MS, false);
}

static bool at_is_terminal(const char *line, bool expect_connect, bool *ok)
{
    if (strcmp(line, "OK") == 0) {
        *ok = true;
        return true;
    }
    if (expect_connect && strcmp(line, "CONNECT") == 0) {
        *ok = true;
        return true;
    }
    if (strcmp(line, "ERROR") == 0 || strcmp(line, "NO CARRIER") == 0 ||
        strcmp(line, "BUSY") == 0 || strcmp(line, "NO ANSWER") == 0 ||
        strcmp(line, "NO DIAL TONE") == 0) {
        *ok = false;
        return true;
    }
    return false;
}

/* Send one AT command and collect response lines until a terminal
 * result or timeout. Returns true on OK (or CONNECT when expect_connect). */
static bool at_send(const char *cmd, uint32_t timeout_ms, bool expect_connect)
{
    ESP_LOGI(TAG, "> %s", cmd);
    (void)uart_flush_input(g_ctx.port);
    char out[AT_LINE_MAX];
    int n = snprintf(out, sizeof(out), "%s\r\n", cmd);
    if (n <= 0 || (size_t)n >= sizeof(out) ||
        uart_write_bytes(g_ctx.port, out, (size_t)n) != n) {
        ESP_LOGE(TAG, "AT write failed: %s", cmd);
        return false;
    }

    uint32_t deadline = xTaskGetTickCount() * portTICK_PERIOD_MS + timeout_ms;
    g_ctx.line[0] = '\0';
    size_t line_len = 0;
    uint8_t chunk[RX_CHUNK];
    while (xTaskGetTickCount() * portTICK_PERIOD_MS < deadline) {
        int r = uart_read_bytes(g_ctx.port, chunk, sizeof(chunk),
                                pdMS_TO_TICKS(20));
        if (r <= 0) continue;
        for (int i = 0; i < r; i++) {
            char c = (char)chunk[i];
            if (c == '\r' || c == '\n') {
                if (line_len == 0) continue;
                g_ctx.line[line_len] = '\0';
                ESP_LOGI(TAG, "< %s", g_ctx.line);
                bool ok = false;
                if (at_is_terminal(g_ctx.line, expect_connect, &ok)) {
                    return ok;
                }
                line_len = 0;
            } else if (line_len + 1 < sizeof(g_ctx.line)) {
                g_ctx.line[line_len++] = c;
            }
        }
    }
    ESP_LOGW(TAG, "AT timeout after %u ms: %s", (unsigned)timeout_ms, cmd);
    return false;
}

static bool at_init_sequence(void)
{
    g_ctx.state = STATE_AT_INIT;
    /* The static table is traversed by index; the APN command runs
     * after CMEE (index 2), before CSQ. */
    for (size_t i = 0; i < sizeof(at_init_seq) / sizeof(at_init_seq[0]); i++) {
        if (i == 3 && !at_configure_apn()) {
            ESP_LOGE(TAG, "AT init failed at CGDCONT");
            return false;
        }
        const at_cmd_t *entry = &at_init_seq[i];
        int attempts = strcmp(entry->cmd, "AT+CGATT=1") == 0 ? 3 : 1;
        bool ok = false;
        for (int a = 0; a < attempts && !ok; a++) {
            ok = at_send(entry->cmd, CONFIG_SIM7670G_AT_TIMEOUT_MS, false);
            if (!ok && a + 1 < attempts) {
                ESP_LOGW(TAG, "retrying %s (%d/%d)", entry->cmd, a + 2, attempts);
                vTaskDelay(pdMS_TO_TICKS(1000));
            }
        }
        if (!ok) {
            ESP_LOGE(TAG, "AT init failed at %s", entry->cmd);
            return false;
        }
        if (entry->delay_ms > 0) {
            vTaskDelay(pdMS_TO_TICKS(entry->delay_ms));
        }
    }
    return true;
}

static bool at_dial(void)
{
    char cmd[64];
    int n = snprintf(cmd, sizeof(cmd), "ATD%s", CONFIG_SIM7670G_DIAL_STRING);
    if (n <= 0 || (size_t)n >= sizeof(cmd)) {
        ESP_LOGE(TAG, "dial string too long");
        return false;
    }
    uint32_t timeout = 5 * (uint32_t)CONFIG_SIM7670G_AT_TIMEOUT_MS;
    if (timeout < DIAL_MIN_TIMEOUT_MS) timeout = DIAL_MIN_TIMEOUT_MS;
    g_ctx.state = STATE_DIAL;
    ESP_LOGI(TAG, "dialing %s (APN %s, timeout %u ms)",
             CONFIG_SIM7670G_DIAL_STRING, CONFIG_SIM7670G_APN,
             (unsigned)timeout);
    if (!at_send(cmd, timeout, true)) {
        ESP_LOGE(TAG, "dial failed");
        return false;
    }
    /* Modem is switching from command mode to PPP framing. */
    vTaskDelay(pdMS_TO_TICKS(500));
    return true;
}

static u32_t pppos_output_cb(ppp_pcb *pcb, const void *data, u32_t len, void *ctx)
{
    (void)pcb;
    (void)ctx;
    int written = uart_write_bytes(g_ctx.port, (const char *)data, (size_t)len);
    return written > 0 ? (u32_t)written : 0;
}

static void ppp_link_status_cb(ppp_pcb *pcb, int err_code, void *ctx)
{
    (void)ctx;
    if (err_code == PPPERR_NONE) {
        g_ctx.state = STATE_LINK_UP;
        char addr[16];
        ip4addr_ntoa_r(netif_ip4_addr(pcb->netif), addr, sizeof(addr));
        ESP_LOGI(TAG, "PPP link up, IPv4 %s", addr);
    } else {
        g_ctx.state = STATE_DOWN;
        ESP_LOGW(TAG, "PPP link down (err %d)", err_code);
        xSemaphoreGive(link_down_sem);
    }
}

static void ppp_phase_cb(ppp_pcb *pcb, u8_t phase, void *ctx)
{
    (void)pcb;
    (void)ctx;
    static const char *names[] = {
        "DEAD", "MASTER", "HOLDOFF", "INITIALIZE", "SERIALCONN", "DORMANT",
        "ESTABLISH", "AUTHENTICATE", "CALLBACK", "NETWORK", "RUNNING",
        "TERMINATE", "DISCONNECT",
    };
    ESP_LOGI(TAG, "PPP phase %s", phase < sizeof(names) / sizeof(names[0])
                                  ? names[phase] : "UNKNOWN");
}

static void uart_rx_task(void *param)
{
    (void)param;
    uint8_t chunk[RX_CHUNK];
    while (rx_active) {
        int n = uart_read_bytes(g_ctx.port, chunk, sizeof(chunk),
                                pdMS_TO_TICKS(50));
        if (n > 0 && g_ctx.pcb != NULL) {
            pppos_input_tcpip(g_ctx.pcb, chunk, n);
        }
    }
    rx_task_handle = NULL;
    xSemaphoreGive(rx_done_sem);
    vTaskDelete(NULL);
}

static void ppp_manager_task(void *param)
{
    (void)param;
    while (1) {
        if (!at_init_sequence()) {
            vTaskDelay(pdMS_TO_TICKS(REDIAL_DELAY_MS));
            continue;
        }
        if (!at_dial()) {
            vTaskDelay(pdMS_TO_TICKS(REDIAL_DELAY_MS));
            continue;
        }
        rx_active = true;
        if (xTaskCreate(uart_rx_task, "ppp_rx", 4096, NULL, 5,
                        &rx_task_handle) != pdPASS) {
            ESP_LOGE(TAG, "UART RX task creation failed");
            rx_active = false;
            vTaskDelay(pdMS_TO_TICKS(REDIAL_DELAY_MS));
            continue;
        }
        if (ppp_connect(g_ctx.pcb, 0) != ERR_OK) {
            ESP_LOGE(TAG, "ppp_connect failed");
            rx_active = false;
            xSemaphoreTake(rx_done_sem, portMAX_DELAY);
            vTaskDelay(pdMS_TO_TICKS(REDIAL_DELAY_MS));
            continue;
        }
        xSemaphoreTake(link_down_sem, portMAX_DELAY);
        rx_active = false;
        xSemaphoreTake(rx_done_sem, portMAX_DELAY);
        ESP_LOGI(TAG, "redialing after link down");
        vTaskDelay(pdMS_TO_TICKS(REDIAL_DELAY_MS));
    }
}

static void uart_init(void)
{
    uart_config_t cfg = {
        .baud_rate = CONFIG_SIM7670G_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(UART_PORT, 2048, 1024, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_PORT, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(UART_PORT, CONFIG_SIM7670G_UART_TX_GPIO,
                                 CONFIG_SIM7670G_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
}

static void pwrkey_pulse(void)
{
    int gpio = CONFIG_SIM7670G_PWRKEY_GPIO;
    if (gpio < 0) return;
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << gpio,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
    ESP_ERROR_CHECK(gpio_set_level(gpio, 0));
    vTaskDelay(pdMS_TO_TICKS(1000));
    ESP_ERROR_CHECK(gpio_set_level(gpio, 1));
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());

    g_ctx.port = UART_PORT;
    g_ctx.state = STATE_DOWN;
    link_down_sem = xSemaphoreCreateBinary();
    rx_done_sem = xSemaphoreCreateBinary();
    if (link_down_sem == NULL || rx_done_sem == NULL) {
        ESP_LOGE(TAG, "semaphore creation failed");
        return;
    }

    pwrkey_pulse();
    uart_init();

    g_ctx.pcb = pppos_create(&g_ctx.netif, pppos_output_cb,
                             ppp_link_status_cb, NULL);
    if (g_ctx.pcb == NULL) {
        ESP_LOGE(TAG, "pppos_create failed");
        return;
    }
#if PPP_NOTIFY_PHASE
    ppp_set_notify_phase_callback(g_ctx.pcb, ppp_phase_cb);
#endif
#if PPP_IPV4_SUPPORT
    ppp_set_usepeerdns(g_ctx.pcb, 1);
#endif
    if (CONFIG_SIM7670G_PPP_USER[0] != '\0') {
        ppp_set_auth(g_ctx.pcb, PPPAUTHTYPE_PAP,
                     CONFIG_SIM7670G_PPP_USER,
                     CONFIG_SIM7670G_PPP_PASSWORD);
        ESP_LOGI(TAG, "PPP auth enabled (PAP, user %s)",
                 CONFIG_SIM7670G_PPP_USER);
    }

    xTaskCreate(ppp_manager_task, "ppp_mgr", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "SIM7670G PPP manager started (baud %d, APN %s)",
             CONFIG_SIM7670G_UART_BAUD, CONFIG_SIM7670G_APN);
}

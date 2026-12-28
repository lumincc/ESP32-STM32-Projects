#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "gnss_neo6m";

#define BUF_SIZE 256
#define UBX_SYNC_1 0xB5
#define UBX_SYNC_2 0x62

static int pps_count = 0;

static void parse_nmea(const char *line)
{
    if (strncmp(line, "$GP", 3) != 0 && strncmp(line, "$G", 2) != 0) {
        return;
    }
    if (strstr(line, "RMC") != NULL) {
        ESP_LOGI(TAG, "NMEA RMC: %s", line);
    } else if (strstr(line, "GGA") != NULL) {
        ESP_LOGI(TAG, "NMEA GGA: %s", line);
    } else if (strstr(line, "GSA") != NULL) {
        ESP_LOGI(TAG, "NMEA GSA: %s", line);
    }
}

static void uart_task(void *param)
{
    (void)param;
    char line[BUF_SIZE] = {0};
    int idx = 0;
    while (1) {
        uint8_t c = 0;
        int n = uart_read_bytes(CONFIG_GNSS_UART_PORT, &c, 1, 100);
        if (n <= 0) {
            continue;
        }
        if (c == '$') {
            idx = 0;
            line[0] = '$';
            idx = 1;
        } else if (c == '\r' || c == '\n') {
            if (idx > 1) {
                line[idx] = '\0';
                parse_nmea(line);
            }
            idx = 0;
        } else if (idx < BUF_SIZE - 1) {
            line[idx++] = (char)c;
        }
    }
}

static void pps_task(void *param)
{
    (void)param;
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_GNSS_PPS_GPIO,
                                       GPIO_MODE_INPUT));
    bool last = false;
    while (1) {
        bool level = gpio_get_level(CONFIG_GNSS_PPS_GPIO) == 1;
        if (level && !last) {
            pps_count++;
            ESP_LOGI(TAG, "PPS #%d", pps_count);
        }
        last = level;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void app_main(void)
{
    uart_config_t uart_config = {
        .baud_rate = CONFIG_GNSS_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(CONFIG_GNSS_UART_PORT,
                                       BUF_SIZE * 2, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(CONFIG_GNSS_UART_PORT,
                                      &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(CONFIG_GNSS_UART_PORT,
                                 CONFIG_GNSS_TX_GPIO,
                                 CONFIG_GNSS_RX_GPIO, UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));
    ESP_LOGI(TAG, "GNSS UART %d: TX GPIO %d, RX GPIO %d, PPS GPIO %d, "
             "%d baud; UBX sync %02X %02X",
             CONFIG_GNSS_UART_PORT, CONFIG_GNSS_TX_GPIO,
             CONFIG_GNSS_RX_GPIO, CONFIG_GNSS_PPS_GPIO,
             CONFIG_GNSS_BAUD_RATE, UBX_SYNC_1, UBX_SYNC_2);
    xTaskCreatePinnedToCore(uart_task, "uart_task", 4096, NULL, 5, NULL, 0);
    xTaskCreatePinnedToCore(pps_task, "pps_task", 2048, NULL, 5, NULL, 1);
}

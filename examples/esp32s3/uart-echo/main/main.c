#include <stdint.h>
#include <stdlib.h>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "uart_echo";

#define UART_PORT CONFIG_UART_ECHO_PORT_NUM
#define UART_BAUD_RATE CONFIG_UART_ECHO_BAUD_RATE
#define UART_TXD CONFIG_UART_ECHO_TXD
#define UART_RXD CONFIG_UART_ECHO_RXD
#define TASK_STACK_SIZE CONFIG_UART_ECHO_TASK_STACK_SIZE
#define BUF_SIZE 1024

static void echo_task(void *arg)
{
    (void)arg;

    uart_config_t uart_config = {
        .baud_rate = UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_LOGI(TAG, "UART%d: TX GPIO %d, RX GPIO %d, %d baud", UART_PORT,
             UART_TXD, UART_RXD, UART_BAUD_RATE);

    ESP_ERROR_CHECK(uart_driver_install(UART_PORT, BUF_SIZE * 2, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_PORT, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(UART_PORT, UART_TXD, UART_RXD,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    uint8_t *data = (uint8_t *)malloc(BUF_SIZE);
    if (data == NULL) {
        ESP_LOGE(TAG, "Failed to allocate receive buffer");
        vTaskDelete(NULL);
        return;
    }

    while (1) {
        int len = uart_read_bytes(UART_PORT, data, BUF_SIZE - 1,
                                  20 / portTICK_PERIOD_MS);
        if (len > 0) {
            data[len] = '\0';
            ESP_LOGI(TAG, "Recv (%d bytes): %s", len, (char *)data);
            ESP_ERROR_CHECK(uart_write_bytes(UART_PORT, data, len));
        }
    }
}

void app_main(void)
{
    xTaskCreate(echo_task, "uart_echo_task", TASK_STACK_SIZE, NULL, 10, NULL);
}

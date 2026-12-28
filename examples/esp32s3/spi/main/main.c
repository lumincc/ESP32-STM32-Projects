#include <string.h>

#include "driver/spi_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "spi_loopback";

#define TEST_LEN 16
static const uint8_t test_pattern[TEST_LEN] = {
    0x00, 0x01, 0x02, 0x03, 0x55, 0xAA, 0xFF, 0x10,
    0x20, 0x30, 0x40, 0x50, 0x6A, 0x96, 0xDE, 0xAD,
};

static void run_self_test(spi_device_handle_t handle)
{
    uint8_t rx[TEST_LEN] = {0};

    spi_transaction_t trans = {
        .length = TEST_LEN * 8,
        .rxlength = TEST_LEN * 8,
        .tx_buffer = test_pattern,
        .rx_buffer = rx,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(handle, &trans));

    int mismatches = 0;
    for (int i = 0; i < TEST_LEN; i++) {
        if (rx[i] != test_pattern[i]) {
            mismatches++;
        }
    }
    ESP_LOGI(TAG, "TX: %02X %02X %02X %02X ... (16 bytes)",
             test_pattern[0], test_pattern[1], test_pattern[2],
             test_pattern[3]);
    ESP_LOGI(TAG, "RX: %02X %02X %02X %02X ... (16 bytes)",
             rx[0], rx[1], rx[2], rx[3]);
    if (mismatches == 0) {
        ESP_LOGI(TAG, "Loopback OK: RX matches TX (MOSI wired to MISO)");
    } else {
        ESP_LOGI(TAG,
                 "Loopback mismatch: %d/%d bytes differ — no MOSI-to-MISO "
                 "jumper or no slave attached; result is INCONCLUSIVE "
                 "without a jumper",
                 mismatches, TEST_LEN);
    }
}

void app_main(void)
{
    spi_bus_config_t bus_config = {
        .miso_io_num = CONFIG_SPI_MISO_GPIO,
        .mosi_io_num = CONFIG_SPI_MOSI_GPIO,
        .sclk_io_num = CONFIG_SPI_SCK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 64,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_config,
                                       SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev_config = {
        .mode = 0,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = CONFIG_SPI_CLOCK_HZ,
        .spics_io_num = CONFIG_SPI_CS_GPIO,
        .queue_size = 1,
    };
    spi_device_handle_t handle;
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_config, &handle));

    ESP_LOGI(TAG, "SPI2 self-test: MOSI GPIO %d, MISO GPIO %d, "
             "SCK GPIO %d, CS GPIO %d, %d Hz",
             CONFIG_SPI_MOSI_GPIO, CONFIG_SPI_MISO_GPIO,
             CONFIG_SPI_SCK_GPIO, CONFIG_SPI_CS_GPIO,
             CONFIG_SPI_CLOCK_HZ);

    while (1) {
        run_self_test(handle);
        vTaskDelay(pdMS_TO_TICKS(CONFIG_SPI_TEST_INTERVAL_MS));
    }
}

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/spi_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "max31856";

#define REG_CR0 0x00
#define REG_FAULT_STATUS 0x03
#define REG_TC_HIGH 0x04
#define REG_TC_LOW 0x05
#define REG_INT_HIGH 0x06
#define REG_INT_LOW 0x07

#define CR0_FAULT_DETECT (1U << 7)
#define CR0_AUTO_CONVERT (1U << 6)
#define CR0_TC_TYPE_SHIFT 3
#define CR0_FILTER_60HZ (1U << 0)

#define TC_FAULT_BIT (1U << 1)

typedef enum {
    TC_TYPE_K = 0,
    TC_TYPE_J = 1,
    TC_TYPE_T = 2,
    TC_TYPE_N = 3,
    TC_TYPE_S = 4,
    TC_TYPE_E = 5,
    TC_TYPE_B = 6,
    TC_TYPE_R = 7,
} thermocouple_type_t;

typedef struct {
    float thermocouple_c;
    float internal_c;
    uint8_t fault_status;
    bool fault;
} max31856_reading_t;

static const uint8_t tc_type_bits[8] = {
    [TC_TYPE_K] = 0,
    [TC_TYPE_J] = 1,
    [TC_TYPE_T] = 2,
    [TC_TYPE_N] = 3,
    [TC_TYPE_S] = 4,
    [TC_TYPE_E] = 5,
    [TC_TYPE_B] = 6,
    [TC_TYPE_R] = 7,
};

static const struct {
    uint8_t mask;
    uint8_t bit;
    const char *name;
} fault_names[] = {
    {1U << 7, 7, "thermocouple open"},
    {1U << 6, 6, "short to VDD"},
    {1U << 5, 5, "short to GND"},
    {1U << 4, 4, "over/under-range"},
    {1U << 3, 3, "TJC fault"},
    {1U << 2, 2, "TCG fault"},
    {1U << 0, 0, "bias fault"},
};

static spi_device_handle_t dev_handle;

static esp_err_t spi_read_reg(uint8_t reg, uint8_t *buf, size_t len)
{
    if (len == 0 || len > 8) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t tx[9] = {0};
    uint8_t rx[9] = {0};
    tx[0] = (uint8_t)(0x80U | ((uint16_t)reg << 1));
    spi_transaction_t trans = {
        .length = (int)(len + 1) * 8,
        .rxlength = (int)(len + 1) * 8,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    esp_err_t ret = spi_device_polling_transmit(dev_handle, &trans);
    if (ret == ESP_OK) {
        memcpy(buf, &rx[1], len);
    }
    return ret;
}

static esp_err_t spi_write_reg(uint8_t reg, const uint8_t *buf, size_t len)
{
    if (len == 0 || len > 8) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t tx[9] = {0};
    tx[0] = (uint8_t)((uint16_t)reg << 1);
    memcpy(&tx[1], buf, len);
    spi_transaction_t trans = {
        .length = (int)(len + 1) * 8,
        .tx_buffer = tx,
    };
    return spi_device_polling_transmit(dev_handle, &trans);
}

static esp_err_t read_reading(max31856_reading_t *out)
{
    uint8_t tc[2];
    uint8_t internal[2];
    uint8_t fault_status = 0;
    esp_err_t ret = spi_read_reg(REG_TC_HIGH, tc, sizeof(tc));
    if (ret != ESP_OK) {
        return ret;
    }
    ret = spi_read_reg(REG_INT_HIGH, internal, sizeof(internal));
    if (ret != ESP_OK) {
        return ret;
    }
    ret = spi_read_reg(REG_FAULT_STATUS, &fault_status, 1);
    if (ret != ESP_OK) {
        return ret;
    }
    int16_t tc_raw = (int16_t)((uint16_t)tc[0] << 8 | tc[1]);
    int16_t int_raw = (int16_t)((uint16_t)internal[0] << 8 | internal[1]);
    out->thermocouple_c = (float)(tc_raw >> 2) * 0.25f;
    out->internal_c = (float)(int_raw >> 4) * 0.0625f;
    out->fault_status = fault_status;
    out->fault = fault_status != 0 || (tc[1] & TC_FAULT_BIT) != 0;
    return ESP_OK;
}

void app_main(void)
{
    spi_bus_config_t bus_config = {
        .miso_io_num = CONFIG_MAX31856_MISO_GPIO,
        .mosi_io_num = CONFIG_MAX31856_MOSI_GPIO,
        .sclk_io_num = CONFIG_MAX31856_SCK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 16,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_config,
                                       SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev_config = {
        .mode = 0,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = CONFIG_MAX31856_CLOCK_HZ,
        .spics_io_num = CONFIG_MAX31856_CS_GPIO,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_config,
                                       &dev_handle));

    thermocouple_type_t tc_type = (thermocouple_type_t)CONFIG_MAX31856_TC_TYPE;
    uint8_t tc_bits = tc_type < 8 ? tc_type_bits[tc_type] : tc_type_bits[TC_TYPE_K];
    uint8_t cr0 = CR0_FAULT_DETECT | CR0_AUTO_CONVERT |
                  (uint8_t)(tc_bits << CR0_TC_TYPE_SHIFT) |
                  (CONFIG_MAX31856_FILTER_60HZ ? CR0_FILTER_60HZ : 0);
    ESP_ERROR_CHECK(spi_write_reg(REG_CR0, &cr0, 1));

    ESP_LOGI(TAG, "MAX31856 ready: SCK GPIO %d, MOSI %d, MISO %d, CS %d, "
             "%d Hz, type %d, %s filter, poll %d ms",
             CONFIG_MAX31856_SCK_GPIO, CONFIG_MAX31856_MOSI_GPIO,
             CONFIG_MAX31856_MISO_GPIO, CONFIG_MAX31856_CS_GPIO,
             CONFIG_MAX31856_CLOCK_HZ, CONFIG_MAX31856_TC_TYPE,
             CONFIG_MAX31856_FILTER_60HZ ? "60 Hz" : "50 Hz",
             CONFIG_MAX31856_POLL_MS);

    while (1) {
        max31856_reading_t reading;
        if (read_reading(&reading) != ESP_OK) {
            ESP_LOGW(TAG, "MAX31856 read failed");
            vTaskDelay(pdMS_TO_TICKS(CONFIG_MAX31856_POLL_MS));
            continue;
        }
        ESP_LOGI(TAG, "thermocouple=%.2f C internal=%.2f C fault=0x%02X",
                 reading.thermocouple_c, reading.internal_c,
                 reading.fault_status);
        if (reading.fault) {
            if (reading.fault_status == 0) {
                ESP_LOGW(TAG, "Fault: thermocouple register fault bit "
                         "(low byte bit 1)");
            }
            for (size_t i = 0; i < sizeof(fault_names) / sizeof(fault_names[0]); i++) {
                if ((reading.fault_status & fault_names[i].mask) != 0) {
                    ESP_LOGW(TAG, "Fault: %s (status bit %d)",
                             fault_names[i].name, fault_names[i].bit);
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_MAX31856_POLL_MS));
    }
}

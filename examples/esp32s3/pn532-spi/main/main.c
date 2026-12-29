#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "pn532_spi";

#define PN532_PREAMBLE 0x00
#define PN532_START1 0xFF
#define PN532_START2 0xFF
#define PN532_HOST_TO_PN532 0xD4
#define PN532_PN532_TO_HOST 0xD5
#define PN532_ACK 0x01
#define PN532_NACK 0x7F
#define PN532_CMD_READ_FIRMWARE 0x02
#define PN532_CMD_SAM_CONFIG 0x14
#define PN532_CMD_INLISTPASSIVETARGET 0x4A
#define PN532_RESP_INLISTPASSIVETARGET 0x4B
#define PN532_FRAME_MAX 64
#define PN532_ACK_TIMEOUT_MS 100
#define PN532_RESP_TIMEOUT_MS 2000

static spi_device_handle_t dev_handle;

static void spi_write(const uint8_t *data, size_t len)
{
    spi_transaction_t trans = {
        .length = len * 8,
        .tx_buffer = data,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
}

static void spi_read(uint8_t *data, size_t len)
{
    spi_transaction_t trans = {
        .length = len * 8,
        .rx_buffer = data,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
}

static bool wait_irq(int timeout_ms)
{
    int64_t start = xTaskGetTickCount() * portTICK_PERIOD_MS;
    while (gpio_get_level(CONFIG_PN532_SPI_IRQ_GPIO) == 0) {
        if ((xTaskGetTickCount() * portTICK_PERIOD_MS - start) >= timeout_ms) {
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    return true;
}

static esp_err_t send_command(const uint8_t *cmd, size_t cmd_len)
{
    uint8_t frame[PN532_FRAME_MAX];
    size_t idx = 0;
    frame[idx++] = PN532_PREAMBLE;
    frame[idx++] = PN532_START1;
    frame[idx++] = PN532_START2;
    uint8_t len = (uint8_t)(cmd_len + 1);
    frame[idx++] = len;
    frame[idx++] = (uint8_t)(~len + 1);
    frame[idx++] = PN532_HOST_TO_PN532;
    memcpy(frame + idx, cmd, cmd_len);
    idx += cmd_len;
    uint8_t checksum = PN532_HOST_TO_PN532;
    for (size_t i = 0; i < cmd_len; i++) {
        checksum += cmd[i];
    }
    frame[idx++] = (uint8_t)(~checksum + 1);
    frame[idx++] = 0x00;
    spi_write(frame, idx);
    return ESP_OK;
}

static esp_err_t read_response(uint8_t *out, size_t *out_len, int timeout_ms)
{
    if (!wait_irq(timeout_ms)) {
        ESP_LOGW(TAG, "Response timeout");
        return ESP_ERR_TIMEOUT;
    }
    uint8_t hdr[6] = {0};
    spi_read(hdr, sizeof(hdr));
    if (hdr[0] != PN532_PREAMBLE || hdr[1] != PN532_START1 ||
        hdr[2] != PN532_START2) {
        ESP_LOGW(TAG, "Bad response header %02X %02X %02X", hdr[0],
                 hdr[1], hdr[2]);
        return ESP_ERR_INVALID_RESPONSE;
    }
    uint8_t len = hdr[3];
    if (len == 0 || len > PN532_FRAME_MAX - 8) {
        ESP_LOGW(TAG, "Bad response length %d", len);
        return ESP_ERR_INVALID_RESPONSE;
    }
    if ((uint8_t)(hdr[3] + hdr[4]) != 0) {
        ESP_LOGW(TAG, "Response LEN checksum mismatch");
        return ESP_ERR_INVALID_RESPONSE;
    }
    uint8_t tail[len + 2];
    spi_read(tail, sizeof(tail));
    uint8_t checksum = tail[0];
    for (size_t i = 1; i < len; i++) {
        checksum += tail[i];
    }
    if ((uint8_t)(checksum + tail[len]) != 0) {
        ESP_LOGW(TAG, "Response checksum mismatch");
        return ESP_ERR_INVALID_RESPONSE;
    }
    if (tail[len + 1] != 0x00) {
        ESP_LOGW(TAG, "Response postamble %02X", tail[len + 1]);
        return ESP_ERR_INVALID_RESPONSE;
    }
    if (tail[0] == PN532_PN532_TO_HOST) {
        *out_len = len - 1;
        memcpy(out, tail + 2, *out_len);
    } else {
        *out_len = len - 1;
        memcpy(out, tail + 1, *out_len);
    }
    return ESP_OK;
}

static esp_err_t wait_ack(void)
{
    if (!wait_irq(PN532_ACK_TIMEOUT_MS)) {
        return ESP_ERR_TIMEOUT;
    }
    uint8_t ack[6] = {0};
    spi_read(ack, sizeof(ack));
    if (ack[0] == PN532_PREAMBLE && ack[1] == PN532_START1 &&
        ack[2] == PN532_START2 && ack[3] == 0x00 && ack[4] == 0xFF &&
        ack[5] == PN532_ACK) {
        return ESP_OK;
    }
    ESP_LOGW(TAG, "Bad ACK %02X %02X %02X %02X %02X %02X", ack[0], ack[1],
             ack[2], ack[3], ack[4], ack[5]);
    return ESP_ERR_INVALID_RESPONSE;
}

static esp_err_t pn532_command(const uint8_t *cmd, size_t cmd_len,
                               uint8_t *out, size_t *out_len)
{
    esp_err_t ret = send_command(cmd, cmd_len);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = wait_ack();
    if (ret != ESP_OK) {
        return ret;
    }
    return read_response(out, out_len, PN532_RESP_TIMEOUT_MS);
}

static esp_err_t read_firmware(uint8_t *version, uint8_t *firmware)
{
    uint8_t cmd[1] = {PN532_CMD_READ_FIRMWARE};
    uint8_t resp[PN532_FRAME_MAX];
    size_t resp_len = 0;
    esp_err_t ret = pn532_command(cmd, sizeof(cmd), resp, &resp_len);
    if (ret != ESP_OK) {
        return ret;
    }
    if (resp_len < 4 || resp[0] != PN532_CMD_READ_FIRMWARE) {
        ESP_LOGW(TAG, "Unexpected firmware response len %u", (unsigned)resp_len);
        return ESP_ERR_INVALID_RESPONSE;
    }
    *version = resp[1];
    *firmware = resp[2];
    ESP_LOGI(TAG, "PN532 firmware IC %02X version %02X.%02X",
             resp[1], resp[2], resp[3]);
    return ESP_OK;
}

static esp_err_t sam_config(void)
{
    uint8_t cmd[6] = {PN532_CMD_SAM_CONFIG, 0x01, 0x00, 0x01, 0x01, 0x00};
    uint8_t resp[PN532_FRAME_MAX];
    size_t resp_len = 0;
    return pn532_command(cmd, sizeof(cmd), resp, &resp_len);
}

static esp_err_t poll_card(uint8_t *uid, size_t *uid_len)
{
    uint8_t cmd[4] = {PN532_CMD_INLISTPASSIVETARGET, 1, 0, 0};
    uint8_t resp[PN532_FRAME_MAX];
    size_t resp_len = 0;
    esp_err_t ret = pn532_command(cmd, sizeof(cmd), resp, &resp_len);
    if (ret != ESP_OK) {
        return ret;
    }
    if (resp_len < 2 || resp[0] != PN532_RESP_INLISTPASSIVETARGET) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    if (resp[1] == 0) {
        return ESP_ERR_NOT_FOUND;
    }
    if (resp_len < 7) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    uint8_t uid_bytes = resp[5];
    if (uid_bytes == 0 || resp_len < (size_t)(6 + uid_bytes)) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    *uid_len = uid_bytes;
    memcpy(uid, resp + 6, uid_bytes);
    return ESP_OK;
}

void app_main(void)
{
    spi_bus_config_t bus_config = {
        .miso_io_num = CONFIG_PN532_SPI_MISO_GPIO,
        .mosi_io_num = CONFIG_PN532_SPI_MOSI_GPIO,
        .sclk_io_num = CONFIG_PN532_SPI_SCK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = PN532_FRAME_MAX,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_config,
                                       SPI_DMA_CH_AUTO));
    spi_device_interface_config_t dev_config = {
        .mode = 0,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = CONFIG_PN532_SPI_CLOCK_HZ,
        .spics_io_num = CONFIG_PN532_SPI_SS_GPIO,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_config, &dev_handle));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_PN532_SPI_IRQ_GPIO,
                                       GPIO_MODE_INPUT));
    ESP_LOGI(TAG, "PN532 SPI: SCK GPIO %d, MISO GPIO %d, MOSI GPIO %d, "
             "SS GPIO %d, IRQ GPIO %d, %d Hz",
             CONFIG_PN532_SPI_SCK_GPIO, CONFIG_PN532_SPI_MISO_GPIO,
             CONFIG_PN532_SPI_MOSI_GPIO, CONFIG_PN532_SPI_SS_GPIO,
             CONFIG_PN532_SPI_IRQ_GPIO, CONFIG_PN532_SPI_CLOCK_HZ);

    uint8_t version = 0, firmware = 0;
    if (read_firmware(&version, &firmware) != ESP_OK) {
        ESP_LOGW(TAG, "PN532 firmware read failed; check SPI mode jumpers");
        return;
    }
    if (sam_config() != ESP_OK) {
        ESP_LOGW(TAG, "SAM configuration failed");
        return;
    }

    uint8_t last_uid[10];
    size_t last_len = 0;
    while (1) {
        uint8_t uid[10];
        size_t uid_len = 0;
        esp_err_t ret = poll_card(uid, &uid_len);
        if (ret == ESP_OK) {
            if (uid_len != last_len ||
                memcmp(uid, last_uid, uid_len) != 0) {
                ESP_LOGI(TAG, "Card UID (%u bytes):", (unsigned)uid_len);
                for (size_t i = 0; i < uid_len; i++) {
                    ESP_LOGI(TAG, "  %02X", uid[i]);
                }
                memcpy(last_uid, uid, uid_len);
                last_len = uid_len;
            }
        } else if (ret != ESP_ERR_NOT_FOUND) {
            ESP_LOGW(TAG, "Poll failed: %d", (int)ret);
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_PN532_SPI_POLL_INTERVAL_MS));
    }
}

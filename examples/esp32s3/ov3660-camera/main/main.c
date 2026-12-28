#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "driver/uart.h"
#include "esp_cam_ctlr.h"
#include "esp_cam_ctlr_dvp.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "ov3660";

#define SCCB_ADDR 0x3C
#define TIMEOUT_MS 1000
#define FRAME_BUF_MAX (640 * 480)

static esp_cam_ctlr_handle_t cam_handle;
static void *frame_buffer;
static size_t frame_buf_len;
static volatile int frame_count;
static volatile int running;
static volatile int target_fps;

static esp_err_t sccb_read16(uint16_t reg, uint8_t *value,
                             i2c_master_dev_handle_t handle)
{
    uint8_t addr[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
    return i2c_master_transmit_receive(handle, addr, sizeof(addr),
                                       value, 1,
                                       TIMEOUT_MS / portTICK_PERIOD_MS);
}

static void probe_sensor(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_OV3660_SCCB_SDA_GPIO,
        .scl_io_num = CONFIG_OV3660_SCCB_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    if (i2c_new_master_bus(&bus_config, &bus_handle) != ESP_OK) {
        ESP_LOGW(TAG, "SCCB bus init failed");
        return;
    }
    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = SCCB_ADDR,
        .scl_speed_hz = 100000,
    };
    i2c_master_dev_handle_t dev_handle;
    if (i2c_master_bus_add_device(bus_handle, &dev_config,
                                  &dev_handle) != ESP_OK) {
        ESP_LOGW(TAG, "SCCB device add failed at 0x%02X", SCCB_ADDR);
        return;
    }
    uint8_t hi = 0, lo = 0;
    esp_err_t r1 = sccb_read16(0x3000, &hi, dev_handle);
    esp_err_t r2 = sccb_read16(0x300A, &lo, dev_handle);
    if (r1 == ESP_OK && r2 == ESP_OK) {
        ESP_LOGI(TAG, "SCCB chip ID hi 0x%02X lo 0x%02X => 0x%02X%02X",
                 hi, lo, hi, lo);
        if (hi == 0x36 && lo == 0x60) {
            ESP_LOGI(TAG, "OV3660 identified");
        } else {
            ESP_LOGW(TAG, "Unexpected chip ID, format config not applied");
        }
    } else {
        ESP_LOGW(TAG, "SCCB probe failed: hi=%d lo=%d",
                 (int)r1, (int)r2);
    }
}

static bool on_get_new_trans(esp_cam_ctlr_handle_t handle,
                             esp_cam_ctlr_trans_t *trans, void *arg)
{
    (void)handle;
    (void)arg;
    if (!running) {
        return false;
    }
    *trans = (esp_cam_ctlr_trans_t){
        .buffer = frame_buffer,
        .buflen = frame_buf_len,
    };
    return false;
}

static bool on_trans_finished(esp_cam_ctlr_handle_t handle,
                             esp_cam_ctlr_trans_t *trans, void *arg)
{
    (void)handle;
    (void)arg;
    frame_count++;
    ESP_LOGI(TAG, "Frame %d: received %u bytes", frame_count,
             (unsigned)trans->received_size);
    return false;
}

static void uart_task(void *arg)
{
    (void)arg;
    uart_config_t config = {
        .baud_rate = CONFIG_OV3660_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(CONFIG_OV3660_UART_PORT, 1024,
                                        0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(CONFIG_OV3660_UART_PORT, &config));
    ESP_ERROR_CHECK(uart_set_pin(CONFIG_OV3660_UART_PORT,
                                 CONFIG_OV3660_UART_TX_GPIO,
                                 CONFIG_OV3660_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_LOGI(TAG, "UART%d control: TX GPIO %d, RX GPIO %d, %d baud",
             CONFIG_OV3660_UART_PORT, CONFIG_OV3660_UART_TX_GPIO,
             CONFIG_OV3660_UART_RX_GPIO, CONFIG_OV3660_UART_BAUD);

    while (1) {
        char cmd[16] = {0};
        int len = uart_read_bytes(CONFIG_OV3660_UART_PORT, cmd,
                                  sizeof(cmd) - 1,
                                  100 / portTICK_PERIOD_MS);
        if (len <= 0) {
            continue;
        }
        cmd[len] = '\0';
        ESP_LOGI(TAG, "UART cmd: %s", cmd);
        if (strncmp(cmd, "start", 5) == 0) {
            running = 1;
            ESP_ERROR_CHECK(esp_cam_ctlr_start(cam_handle));
        } else if (strncmp(cmd, "stop", 4) == 0) {
            running = 0;
            ESP_ERROR_CHECK(esp_cam_ctlr_stop(cam_handle));
        } else if (strncmp(cmd, "fps", 3) == 0) {
            int fps = atoi(cmd + 3);
            if (fps >= 1 && fps <= 30) {
                target_fps = fps;
                ESP_LOGI(TAG, "Target FPS set to %d (sensor format "
                         "reconfiguration not implemented)", fps);
            }
        } else if (strncmp(cmd, "status", 6) == 0) {
            ESP_LOGI(TAG, "Status: running=%d frames=%d target_fps=%d",
                     running, frame_count, target_fps);
        }
        uart_write_bytes(CONFIG_OV3660_UART_PORT, cmd, len);
    }
}

void app_main(void)
{
    running = 0;
    target_fps = 15;
    probe_sensor();

    esp_cam_ctlr_dvp_pin_config_t pin_cfg = {
        .data_width = CAM_CTLR_DATA_WIDTH_8,
        .data_io = {
            CONFIG_OV3660_D0_GPIO, CONFIG_OV3660_D1_GPIO,
            CONFIG_OV3660_D2_GPIO, CONFIG_OV3660_D3_GPIO,
            CONFIG_OV3660_D4_GPIO, CONFIG_OV3660_D5_GPIO,
            CONFIG_OV3660_D6_GPIO, CONFIG_OV3660_D7_GPIO,
        },
        .vsync_io = CONFIG_OV3660_VSYNC_GPIO,
        .de_io = CONFIG_OV3660_DE_GPIO,
        .pclk_io = CONFIG_OV3660_PCLK_GPIO,
        .xclk_io = CONFIG_OV3660_XCLK_GPIO,
    };
    esp_cam_ctlr_dvp_config_t dvp_config = {
        .ctlr_id = 0,
        .clk_src = CAM_CLK_SRC_DEFAULT,
        .h_res = CONFIG_OV3660_HRES,
        .v_res = CONFIG_OV3660_VRES,
        .input_data_color_type = CAM_CTLR_COLOR_RGB565,
        .cam_data_width = 8,
        .dma_burst_size = 64,
        .pin = &pin_cfg,
        .bk_buffer_dis = 1,
        .pic_format_jpeg = 1,
        .xclk_freq = 20000000,
    };
    ESP_ERROR_CHECK(esp_cam_new_dvp_ctlr(&dvp_config, &cam_handle));

    frame_buf_len = FRAME_BUF_MAX;
    frame_buffer = esp_cam_ctlr_alloc_buffer(
        cam_handle, frame_buf_len,
        MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!frame_buffer) {
        ESP_LOGE(TAG, "Frame buffer allocation failed");
        return;
    }

    esp_cam_ctlr_evt_cbs_t cbs = {
        .on_get_new_trans = on_get_new_trans,
        .on_trans_finished = on_trans_finished,
    };
    ESP_ERROR_CHECK(esp_cam_ctlr_register_event_callbacks(cam_handle,
                                                         &cbs, NULL));
    ESP_ERROR_CHECK(esp_cam_ctlr_enable(cam_handle));

    xTaskCreate(uart_task, "ov3660_uart", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "OV3660 DVP JPEG capture ready: %dx%d, XCLK "
             "20 MHz, SCCB GPIO %d/%d. Send 'start' on UART.",
             CONFIG_OV3660_HRES, CONFIG_OV3660_VRES,
             CONFIG_OV3660_SCCB_SDA_GPIO, CONFIG_OV3660_SCCB_SCL_GPIO);

    while (1) {
        ESP_LOGI(TAG, "Frames=%d, running=%d, target_fps=%d",
                 frame_count, running, target_fps);
        vTaskDelay(pdMS_TO_TICKS(CONFIG_OV3660_REPORT_INTERVAL_MS));
    }
}

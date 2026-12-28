#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "ld2410c";

/* LD2410C output frame: AA FF 04 <type> <6 data bytes> 55 FE.
 * Type 0x00: moving/still detection. Bytes 4-5 moving distance
 * (little-endian, cm), byte 6 moving energy, bytes 7-8 still
 * distance (little-endian, cm), byte 9 still energy. */

#define FRAME_LEN 12
#define TYPE_DETECTION 0x00
#define TYPE_GATE 0x01
#define TIMEOUT_MS 1000

typedef enum {
    STATE_NONE = 0,
    STATE_MOVING,
    STATE_STILL,
    STATE_BOTH,
} presence_state_t;

static presence_state_t state_from(int moving_energy, int still_energy)
{
    bool moving = moving_energy > 0;
    bool still = still_energy > 0;
    if (moving && still) {
        return STATE_BOTH;
    }
    if (moving) {
        return STATE_MOVING;
    }
    if (still) {
        return STATE_STILL;
    }
    return STATE_NONE;
}

static const char *state_name(presence_state_t state)
{
    switch (state) {
    case STATE_MOVING: return "moving";
    case STATE_STILL: return "still";
    case STATE_BOTH: return "moving+still";
    default: return "none";
    }
}

#if CONFIG_LD2410C_OLED_ENABLED
#define OLED_WIDTH 128
#define OLED_HEIGHT 64
#define OLED_PAGES (OLED_HEIGHT / 8)
#define OLED_ADDR 0x3C
static i2c_master_dev_handle_t oled_handle;
static uint8_t oled_fb[OLED_WIDTH * OLED_PAGES];

static esp_err_t oled_send_cmds(const uint8_t *cmds, size_t n)
{
    uint8_t buf[64];
    if (n + 1 > sizeof(buf)) {
        return ESP_ERR_INVALID_ARG;
    }
    buf[0] = 0x00;
    memcpy(buf + 1, cmds, n);
    return i2c_master_transmit(oled_handle, buf, n + 1,
                               TIMEOUT_MS / portTICK_PERIOD_MS);
}

static void oled_set_pixel(int x, int y, bool on)
{
    if (x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT) {
        return;
    }
    uint8_t *byte = &oled_fb[(y >> 3) * OLED_WIDTH + x];
    if (on) {
        *byte |= (uint8_t)(1u << (y & 7));
    } else {
        *byte &= (uint8_t)~(1u << (y & 7));
    }
}

static void oled_draw(void)
{
    for (int page = 0; page < OLED_PAGES; page++) {
        uint8_t cmds[6] = {0x21, 0x00, (uint8_t)(OLED_WIDTH - 1),
                           0x22, (uint8_t)page, (uint8_t)(page + 1)};
        (void)oled_send_cmds(cmds, sizeof(cmds));
        uint8_t buf[OLED_WIDTH + 1];
        buf[0] = 0x40;
        memcpy(buf + 1, &oled_fb[page * OLED_WIDTH], OLED_WIDTH);
        ESP_ERROR_CHECK(i2c_master_transmit(oled_handle, buf, sizeof(buf),
                                            TIMEOUT_MS / portTICK_PERIOD_MS));
    }
}

static void oled_init(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_LD2410C_OLED_SDA_GPIO,
        .scl_io_num = CONFIG_LD2410C_OLED_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));
    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OLED_ADDR,
        .scl_speed_hz = 400000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &oled_handle));
    static const uint8_t init_seq[] = {
        0xAE, 0xD5, 0x80, 0xA8, (uint8_t)OLED_HEIGHT, 0xD3, 0x00,
        0x20, 0x00, 0x8D, 0x14, 0xA1, 0xC8, 0xA6, 0x81, 0x80,
        0xD9, 0x21, 0xAF,
    };
    ESP_ERROR_CHECK(oled_send_cmds(init_seq, sizeof(init_seq)));
}

static void oled_draw_energy(int moving_energy, int still_energy)
{
    memset(oled_fb, 0, sizeof(oled_fb));
    int energies[2] = {moving_energy, still_energy};
    for (int row = 0; row < 2; row++) {
        int y0 = 4 + row * 20;
        for (int x = 0; x < OLED_WIDTH; x++) {
            oled_set_pixel(x, y0, true);
        }
        int len = energies[row] * 120 / 255;
        for (int x = 4; x < 4 + len; x++) {
            for (int y = y0 + 1; y < y0 + 10; y++) {
                oled_set_pixel(x, y, true);
            }
        }
    }
    oled_draw();
}
#endif

static void handle_frame(const uint8_t *frame, int len,
                         presence_state_t *prev, int *frames, int *bad,
                         int *moving_dist, int *moving_energy,
                         int *still_dist, int *still_energy)
{
    if (len < FRAME_LEN || frame[3] == TYPE_GATE) {
        return;
    }
    if (frame[3] != TYPE_DETECTION) {
        (*bad)++;
        return;
    }
    (*frames)++;
    *moving_dist = frame[4] | (frame[5] << 8);
    *moving_energy = frame[6];
    *still_dist = frame[7] | (frame[8] << 8);
    *still_energy = frame[9];
    presence_state_t state = state_from(*moving_energy, *still_energy);
    if (state != *prev) {
        ESP_LOGI(TAG, "State change: %s, moving %d cm energy %d, "
                 "still %d cm energy %d", state_name(state),
                 *moving_dist, *moving_energy, *still_dist,
                 *still_energy);
        *prev = state;
#if CONFIG_LD2410C_OLED_ENABLED
        oled_draw_energy(*moving_energy, *still_energy);
#endif
    }
}

void app_main(void)
{
    uart_config_t uart_config = {
        .baud_rate = CONFIG_LD2410C_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(CONFIG_LD2410C_UART_PORT, 1024,
                                        0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(CONFIG_LD2410C_UART_PORT,
                                      &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(CONFIG_LD2410C_UART_PORT,
                                 CONFIG_LD2410C_TX_GPIO,
                                 CONFIG_LD2410C_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_LOGI(TAG, "LD2410C: UART%d TX GPIO %d, RX GPIO %d, %d baud. "
             "VCC 5 V. Frame AA FF 04 00 ... 55 FE",
             CONFIG_LD2410C_UART_PORT, CONFIG_LD2410C_TX_GPIO,
             CONFIG_LD2410C_RX_GPIO, CONFIG_LD2410C_BAUD);

#if CONFIG_LD2410C_OLED_ENABLED
    oled_init();
    ESP_LOGI(TAG, "OLED enabled: SDA GPIO %d, SCL GPIO %d, addr 0x%02X",
             CONFIG_LD2410C_OLED_SDA_GPIO,
             CONFIG_LD2410C_OLED_SCL_GPIO, OLED_ADDR);
#endif

    uint8_t frame[24];
    int idx = 0;
    presence_state_t prev = STATE_NONE;
    int frames = 0, bad = 0;
    int moving_dist = 0, moving_energy = 0;
    int still_dist = 0, still_energy = 0;
    int64_t last_heartbeat = esp_timer_get_time();

    while (1) {
        uint8_t c = 0;
        int n = uart_read_bytes(CONFIG_LD2410C_UART_PORT, &c, 1,
                                100 / portTICK_PERIOD_MS);
        if (n > 0) {
            if (idx == 0 && c != 0xAA) {
                continue;
            }
            if (idx == 1 && c != 0xFF) {
                idx = 0;
                continue;
            }
            if (idx == 2 && c != 0x04) {
                idx = 0;
                continue;
            }
            if (idx >= (int)sizeof(frame)) {
                idx = 0;
                continue;
            }
            frame[idx] = c;
            idx++;
            if (idx >= 2 && frame[idx - 2] == 0x55 &&
                frame[idx - 1] == 0xFE) {
                handle_frame(frame, idx, &prev, &frames, &bad,
                             &moving_dist, &moving_energy,
                             &still_dist, &still_energy);
                idx = 0;
            }
        }
        if (esp_timer_get_time() - last_heartbeat >=
            (int64_t)CONFIG_LD2410C_HEARTBEAT_MS * 1000) {
            last_heartbeat = esp_timer_get_time();
            ESP_LOGI(TAG, "Heartbeat: state %s, moving %d cm energy %d, "
                     "still %d cm energy %d, frames %d, bad %d",
                     state_name(prev), moving_dist, moving_energy,
                     still_dist, still_energy, frames, bad);
        }
    }
}

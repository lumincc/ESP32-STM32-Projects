#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_console.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/uart_types.h"

#define TAG "obd-kline"

#define KL_BAUD 10400
#define KL_PORT UART_NUM_1
#define KL_SOURCE 0x33
#define KL_TARGET (uint8_t)CONFIG_OBD_KLINE_TARGET
#define KL_TIMEOUT pdMS_TO_TICKS(CONFIG_OBD_KLINE_RESPONSE_TIMEOUT_MS)
#define FRAME_MAX 32

static bool session_open;

static void kl_uart_init(void)
{
    uart_config_t cfg = {
        .baud_rate = KL_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(KL_PORT, 1024, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(KL_PORT, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(KL_PORT, CONFIG_OBD_KLINE_TX_GPIO,
                                 CONFIG_OBD_KLINE_RX_GPIO, UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));
}

static uint8_t frame_checksum(const uint8_t *frame, size_t len)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) {
        sum ^= frame[i];
    }
    return sum;
}

/* Send a KWP2000 frame: 68 target source (len|0xF0) data... checksum */
static bool kl_send_frame(uint8_t target, uint8_t source, const uint8_t *data, size_t len)
{
    uint8_t frame[FRAME_MAX];
    if (len + 5 > FRAME_MAX) {
        return false;
    }
    frame[0] = 0x68;
    frame[1] = target;
    frame[2] = source;
    frame[3] = (uint8_t)(len | 0xF0);
    memcpy(frame + 4, data, len);
    frame[4 + len] = frame_checksum(frame, 4 + len);
    return uart_write_bytes(KL_PORT, (const char *)frame, 5 + len) == (int)(5 + len);
}

/* Read one frame; returns data length (without header/checksum) or -1. */
static int kl_read_frame(uint8_t *target, uint8_t *source, uint8_t *data, size_t *data_len)
{
    uint8_t header[4];
    if (uart_read_bytes(KL_PORT, header, 4, KL_TIMEOUT) != 4) {
        return -1;
    }
    if (header[0] != 0x68) {
        return -1;
    }
    size_t len = (size_t)(header[3] & 0x0F);
    if (len + 1 > FRAME_MAX - 4) {
        return -1;
    }
    uint8_t tail[FRAME_MAX];
    if (uart_read_bytes(KL_PORT, tail, len + 1, KL_TIMEOUT) != (int)(len + 1)) {
        return -1;
    }
    uint8_t expect = frame_checksum(header, 4);
    for (size_t i = 0; i < len; i++) {
        expect ^= tail[i];
    }
    if (expect != tail[len]) {
        return -1;
    }
    *target = header[1];
    *source = header[2];
    memcpy(data, tail, len);
    *data_len = len;
    return 0;
}

static bool kl_start_communication(void)
{
    uint8_t req[2] = {0x81, 0x00};
    if (!kl_send_frame(KL_TARGET, KL_SOURCE, req, sizeof(req))) {
        return false;
    }
    uint8_t target, source, data[FRAME_MAX];
    size_t data_len;
    if (kl_read_frame(&target, &source, data, &data_len) != 0) {
        return false;
    }
    return data_len >= 2 && data[0] == 0x81 && data[1] == 0x00;
}

static bool kl_fast_init(void)
{
    /* 25 ms line-low, 25 ms line-high, then StartCommunication */
    ESP_ERROR_CHECK(uart_set_line_inverse(KL_PORT, UART_SIGNAL_TXD_INV));
    vTaskDelay(pdMS_TO_TICKS(25));
    ESP_ERROR_CHECK(uart_set_line_inverse(KL_PORT, 0));
    vTaskDelay(pdMS_TO_TICKS(25));
    bool ok = kl_start_communication();
    session_open = ok;
    return ok;
}

static void kl_send_5baud(uint8_t value)
{
    /* Bit-bang the address byte on the TX pin at 200 ms per bit */
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << CONFIG_OBD_KLINE_TX_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
    gpio_set_level((gpio_num_t)CONFIG_OBD_KLINE_TX_GPIO, 0); /* start bit */
    esp_rom_delay_us(200000);
    for (int i = 0; i < 8; i++) {
        gpio_set_level((gpio_num_t)CONFIG_OBD_KLINE_TX_GPIO, (value >> i) & 1);
        esp_rom_delay_us(200000);
    }
    gpio_set_level((gpio_num_t)CONFIG_OBD_KLINE_TX_GPIO, 1); /* stop bit */
    esp_rom_delay_us(200000);
    /* hand the pin back to the UART */
    ESP_ERROR_CHECK(uart_set_pin(KL_PORT, CONFIG_OBD_KLINE_TX_GPIO,
                                 CONFIG_OBD_KLINE_RX_GPIO, UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));
}

static bool kl_slow_init(void)
{
    vTaskDelay(pdMS_TO_TICKS(300)); /* idle bus */
    kl_send_5baud(0x33);
    uint8_t sync;
    if (uart_read_bytes(KL_PORT, &sync, 1, pdMS_TO_TICKS(400)) != 1 || sync != 0x55) {
        ESP_LOGW(TAG, "slow init: no 0x55 sync");
        return false;
    }
    uint8_t keywords[2];
    if (uart_read_bytes(KL_PORT, keywords, 2, pdMS_TO_TICKS(100)) != 2) {
        ESP_LOGW(TAG, "slow init: keywords missing");
        return false;
    }
    uint8_t ack = (uint8_t)~0x33;
    if (uart_write_bytes(KL_PORT, (const char *)&ack, 1) != 1) {
        return false;
    }
    bool ok = kl_start_communication();
    session_open = ok;
    return ok;
}

/* One request/response round trip; returns data length or -1. */
static int kl_request(uint8_t pid, const uint8_t *extra, size_t extra_len,
                      uint8_t *resp, size_t *resp_len)
{
    uint8_t req[FRAME_MAX];
    req[0] = pid;
    if (extra_len > 0 && extra != NULL) {
        memcpy(req + 1, extra, extra_len);
    }
    if (!kl_send_frame(KL_TARGET, KL_SOURCE, req, 1 + extra_len)) {
        return -1;
    }
    uint8_t target, source;
    if (kl_read_frame(&target, &source, resp, resp_len) != 0) {
        return -1;
    }
    return 0;
}

static void print_hex(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        printf("%02x ", data[i]);
    }
}

static void decode_pid(uint8_t pid, const uint8_t *data, size_t len)
{
    if (len < 1) {
        printf("pid %02x: no data\n", pid);
        return;
    }
    switch (pid) {
    case 0x04:
        if (len >= 1) {
            printf("pid 04 calculated load: %.1f%%\n", data[0] * 100.0f / 255.0f);
        }
        break;
    case 0x0B:
        if (len >= 1) {
            printf("pid 0b intake manifold pressure: %d kPa\n", data[0]);
        }
        break;
    case 0x0C:
        if (len >= 2) {
            printf("pid 0c engine RPM: %d\n", ((data[0] << 8) | data[1]) / 4);
        }
        break;
    case 0x0D:
        if (len >= 1) {
            printf("pid 0d vehicle speed: %d km/h\n", data[0]);
        }
        break;
    case 0x0F:
        if (len >= 1) {
            printf("pid 0f coolant temperature: %d C\n", (int)data[0] - 40);
        }
        break;
    case 0x10:
        if (len >= 2) {
            printf("pid 10 MAF: %.2f g/s\n",
                   ((data[0] << 8) | data[1]) * 0.01f);
        }
        break;
    case 0x11:
        if (len >= 1) {
            printf("pid 11 throttle position: %.1f%%\n", data[0] * 100.0f / 255.0f);
        }
        break;
    case 0x14:
        if (len >= 1) {
            printf("pid 14 O2 sensor voltage: %.3f V\n", data[0] * 0.005f);
        }
        break;
    default:
        printf("pid %02x raw: ", pid);
        print_hex(data, len);
        printf("\n");
        break;
    }
}

static void print_dtc(uint16_t code)
{
    const char *type;
    switch ((code >> 14) & 0x03) {
    case 0: type = "P"; break;
    case 1: type = "C"; break;
    case 2: type = "B"; break;
    default: type = "U"; break;
    }
    printf("%s%X%02X\n", type, (code >> 8) & 0x3F, code & 0xFF);
}

static int init_cmd(int argc, char **argv)
{
    if (argc != 2) {
        printf("usage: init <fast|slow>\n");
        return 1;
    }
    bool ok;
    if (strcmp(argv[1], "fast") == 0) {
        ok = kl_fast_init();
    } else if (strcmp(argv[1], "slow") == 0) {
        ok = kl_slow_init();
    } else {
        printf("unknown mode: %s\n", argv[1]);
        return 1;
    }
    printf("init %s: %s\n", argv[1], ok ? "OK" : "FAILED");
    return ok ? 0 : 1;
}

static int pid_cmd(int argc, char **argv)
{
    if (argc != 2) {
        printf("usage: pid <hex>\n");
        return 1;
    }
    if (!session_open) {
        printf("no session; run 'init fast' or 'init slow' first\n");
        return 1;
    }
    uint8_t pid = (uint8_t)strtol(argv[1], NULL, 16);
    uint8_t extra[1] = {pid};
    uint8_t resp[FRAME_MAX];
    size_t resp_len;
    if (kl_request(0x01, extra, 1, resp, &resp_len) != 0) {
        printf("pid %02x: no response\n", pid);
        return 1;
    }
    if (resp_len < 2 || resp[0] != 0x41 || resp[1] != pid) {
        printf("pid %02x: unexpected response\n", pid);
        return 1;
    }
    decode_pid(pid, resp + 2, resp_len - 2);
    return 0;
}

static int dtc_cmd(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    if (!session_open) {
        printf("no session; run 'init fast' or 'init slow' first\n");
        return 1;
    }
    uint8_t resp[FRAME_MAX];
    size_t resp_len;
    if (kl_request(0x03, NULL, 0, resp, &resp_len) != 0) {
        printf("dtc: no response\n");
        return 1;
    }
    if (resp_len < 1 || resp[0] != 0x43) {
        printf("dtc: unexpected response\n");
        return 1;
    }
    if (resp_len == 1) {
        printf("dtc: none stored\n");
        return 0;
    }
    for (size_t i = 1; i + 1 < resp_len; i += 2) {
        print_dtc((uint16_t)((resp[i] << 8) | resp[i + 1]));
    }
    return 0;
}

static int live_cmd(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    if (!session_open) {
        printf("no session; run 'init fast' or 'init slow' first\n");
        return 1;
    }
    static const uint8_t pids[] = {0x0C, 0x0D, 0x0F, 0x10, 0x11, 0x04};
    for (int round = 0; round < 3; round++) {
        for (size_t i = 0; i < sizeof(pids); i++) {
            uint8_t extra[1] = {pids[i]};
            uint8_t resp[FRAME_MAX];
            size_t resp_len;
            if (kl_request(0x01, extra, 1, resp, &resp_len) == 0 &&
                resp_len >= 2 && resp[0] == 0x41 && resp[1] == pids[i]) {
                decode_pid(pids[i], resp + 2, resp_len - 2);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    return 0;
}

void app_main(void)
{
    kl_uart_init();

    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "obd>";
    repl_config.max_cmdline_length = 128;
    esp_console_dev_usb_serial_jtag_config_t dev_config =
        ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    esp_console_repl_t *repl = NULL;
    ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&dev_config, &repl_config, &repl));

    esp_console_register_help_command();
    const esp_console_cmd_t cmds[] = {
        {.command = "init", .help = "init <fast|slow>", .func = &init_cmd},
        {.command = "pid", .help = "pid <hex>  read mode 01 PID", .func = &pid_cmd},
        {.command = "dtc", .help = "dtc  read stored trouble codes", .func = &dtc_cmd},
        {.command = "live", .help = "live  poll common PIDs 3 rounds", .func = &live_cmd},
    };
    for (size_t i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++) {
        ESP_ERROR_CHECK(esp_console_cmd_register(&cmds[i]));
    }

    ESP_ERROR_CHECK(esp_console_start_repl(repl));
    ESP_LOGI(TAG, "obd-kline ready (UART1 %d baud)", KL_BAUD);
}

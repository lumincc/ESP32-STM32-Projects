#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/spi_master.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "usb/usb_host.h"

#define TAG "usb-bms-can"

#define CDC_MAX_TRANSFER 64
#define CSV_LINE_MAX 128

#define MCP_INSTR_WRITE 0x02
#define MCP_INSTR_READ 0x03
#define MCP_INSTR_BIT_MODIFY 0x05
#define MCP_INSTR_LOAD_TX0 0x40
#define MCP_INSTR_RTS_TX0 0x81
#define MCP_INSTR_RESET 0xC0

#define MCP_CANCTRL 0x0F
#define MCP_CANSTAT 0x0E
#define MCP_CNF1 0x2A
#define MCP_CNF2 0x2B
#define MCP_CNF3 0x2C
#define MCP_TXB0CTRL 0x30
#define MCP_TXB0SIDH 0x31
#define MCP_TXB0SIDL 0x32
#define MCP_TXB0DLC 0x35
#define MCP_TXB0D0 0x36

static usb_host_client_handle_t client_hdl;
static usb_device_handle_t dev_hdl;
static bool bms_attached;
static uint8_t bms_iface;
static uint8_t ep_in;
static usb_transfer_t *in_transfer;

static spi_device_handle_t spi_dev;

static volatile float pack_voltage;
static volatile float pack_current;
static volatile uint16_t cell_min_mv;
static volatile uint16_t cell_max_mv;
static volatile int64_t last_update_us;
static volatile bool data_valid;

static void mcp_transfer(const uint8_t *tx, uint8_t *rx, size_t len)
{
    spi_transaction_t trans = {
        .length = len * 8,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(spi_dev, &trans));
}

static void mcp_write_reg(uint8_t addr, uint8_t value)
{
    uint8_t tx[3] = {MCP_INSTR_WRITE, addr, value};
    mcp_transfer(tx, NULL, sizeof(tx));
}

static uint8_t mcp_read_reg(uint8_t addr)
{
    uint8_t tx[3] = {MCP_INSTR_READ, addr, 0xFF};
    uint8_t rx[3] = {0};
    mcp_transfer(tx, rx, sizeof(tx));
    return rx[2];
}

static void mcp_reset(void)
{
    uint8_t cmd = MCP_INSTR_RESET;
    mcp_transfer(&cmd, NULL, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
}

static bool mcp_init(void)
{
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = CONFIG_USB_BMS_SPI_MOSI_GPIO,
        .miso_io_num = CONFIG_USB_BMS_SPI_MISO_GPIO,
        .sclk_io_num = CONFIG_USB_BMS_SPI_SCK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_cfg, SPI_DMA_DISABLED));
    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = CONFIG_USB_BMS_SPI_CLOCK_HZ,
        .mode = 0,
        .spics_io_num = CONFIG_USB_BMS_SPI_CS_GPIO,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_cfg, &spi_dev));

    mcp_reset();
    if (mcp_read_reg(MCP_CANSTAT) != 0x80) {
        ESP_LOGW(TAG, "MCP2515 not in config mode after reset (status 0x%02X)",
                 mcp_read_reg(MCP_CANSTAT));
        return false;
    }
    uint8_t cnf1, cnf2, cnf3;
    if (CONFIG_USB_BMS_OSC_HZ == 8000000) {
        cnf1 = 0x00; cnf2 = 0x91; cnf3 = 0x01;
    } else if (CONFIG_USB_BMS_OSC_HZ == 16000000) {
        cnf1 = 0x01; cnf2 = 0x91; cnf3 = 0x01;
    } else {
        ESP_LOGE(TAG, "unsupported crystal %d Hz", CONFIG_USB_BMS_OSC_HZ);
        return false;
    }
    mcp_write_reg(MCP_CNF1, cnf1);
    mcp_write_reg(MCP_CNF2, cnf2);
    mcp_write_reg(MCP_CNF3, cnf3);
    mcp_write_reg(MCP_CANCTRL, 0x00); /* normal mode */
    for (int i = 0; i < 20; i++) {
        if ((mcp_read_reg(MCP_CANSTAT) & 0xE0) == 0x00) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if ((mcp_read_reg(MCP_CANSTAT) & 0xE0) != 0x00) {
        ESP_LOGE(TAG, "MCP2515 did not enter normal mode");
        return false;
    }
    ESP_LOGI(TAG, "MCP2515 online: %d kbit/s, crystal %d Hz",
             CONFIG_USB_BMS_CAN_BITRATE, CONFIG_USB_BMS_OSC_HZ);
    return true;
}

static bool mcp_send_0x300(const uint8_t data[8])
{
    uint8_t tx[13];
    tx[0] = MCP_INSTR_LOAD_TX0;
    tx[1] = 0x03; /* SIDH: 0x300 >> 3 */
    tx[2] = 0x00; /* SIDL: (0x300 & 0x07) << 5 = 0 */
    tx[3] = 0x00; /* EID8 */
    tx[4] = 0x00; /* EID0 */
    tx[5] = 0x08; /* DLC 8, standard frame */
    memcpy(tx + 6, data, 8);
    mcp_transfer(tx, NULL, sizeof(tx));
    uint8_t rts = MCP_INSTR_RTS_TX0;
    mcp_transfer(&rts, NULL, 1);
    return true;
}

static void build_status_frame(uint8_t data[8])
{
    uint16_t u_pack = (uint16_t)(pack_voltage * 100.0f + 0.5f);
    int16_t i_pack = (int16_t)(pack_current * 10.0f);
    uint16_t delta = cell_max_mv > cell_min_mv ? cell_max_mv - cell_min_mv : 0;
    uint8_t alert = (pack_voltage * 10.0f < CONFIG_USB_BMS_LOW_VOLTAGE_V ||
                     delta >= CONFIG_USB_BMS_DELTA_ALERT_MV) ? 1 : 0;
    data[0] = (uint8_t)(u_pack & 0xFF);
    data[1] = (uint8_t)(u_pack >> 8);
    data[2] = (uint8_t)((uint16_t)i_pack & 0xFF);
    data[3] = (uint8_t)((uint16_t)i_pack >> 8);
    data[4] = (uint8_t)(delta & 0xFF);
    data[5] = (uint8_t)(delta >> 8);
    data[6] = alert;
    data[7] = 0;
}

/* Parse one CSV line: fields pack_voltage,current,min_cell,max_cell
 * in volts and amperes; anything else is ignored. */
static void parse_csv_line(const char *line)
{
    char *copy = strdup(line);
    if (!copy) {
        return;
    }
    char *fields[4];
    int n = 0;
    char *save = NULL;
    for (char *tok = strtok_r(copy, ",;\r\n", &save);
         tok && n < 4; tok = strtok_r(NULL, ",;\r\n", &save)) {
        fields[n++] = tok;
    }
    if (n == 4) {
        float v = strtof(fields[0], NULL);
        float a = strtof(fields[1], NULL);
        float lo = strtof(fields[2], NULL);
        float hi = strtof(fields[3], NULL);
        if (v > 0.0f && v < 200.0f) {
            pack_voltage = v;
            pack_current = a;
            cell_min_mv = (uint16_t)(lo * 1000.0f);
            cell_max_mv = (uint16_t)(hi * 1000.0f);
            last_update_us = esp_timer_get_time();
            data_valid = true;
        }
    }
    free(copy);
}

static void bms_reset(void)
{
    if (dev_hdl && bms_attached) {
        usb_host_interface_release(client_hdl, dev_hdl, bms_iface);
    }
    if (in_transfer) {
        usb_host_transfer_free(in_transfer);
        in_transfer = NULL;
    }
    if (dev_hdl) {
        usb_host_device_close(client_hdl, dev_hdl);
        dev_hdl = NULL;
    }
    bms_attached = false;
}

static bool find_cdc_data_interface(const usb_config_desc_t *config_desc)
{
    int offset = 9;
    while (offset < config_desc->wTotalLength) {
        uint8_t len = config_desc->val[offset];
        uint8_t type = config_desc->val[offset + 1];
        if (len == 0 || offset + len > config_desc->wTotalLength) {
            break;
        }
        if (type == 0x04 && len >= 9 &&
            (config_desc->val[offset + 5] == 0x02 ||
             config_desc->val[offset + 5] == 0x10)) {
            uint8_t iface_num = config_desc->val[offset + 2];
            int p = offset + len;
            uint8_t found_in = 0;
            while (p < config_desc->wTotalLength) {
                uint8_t elen = config_desc->val[p];
                uint8_t etype = config_desc->val[p + 1];
                if (elen == 0 || p + elen > config_desc->wTotalLength) {
                    break;
                }
                if (etype == 0x04) {
                    break;
                }
                if (etype == 0x05 && elen >= 7) {
                    uint8_t addr = config_desc->val[p + 2];
                    uint8_t attr = config_desc->val[p + 3];
                    if ((attr & 0x03) == 0x02 && (addr & 0x80)) {
                        found_in = addr;
                    }
                }
                p += elen;
            }
            if (found_in != 0) {
                bms_iface = iface_num;
                ep_in = found_in;
                return true;
            }
        }
        offset += len;
    }
    return false;
}

static void in_cb(usb_transfer_t *transfer)
{
    if (transfer->status == USB_TRANSFER_STATUS_COMPLETED &&
        transfer->actual_num_bytes > 0) {
        static char line[CSV_LINE_MAX];
        static size_t line_len;
        for (int i = 0; i < transfer->actual_num_bytes; i++) {
            char c = (char)transfer->data_buffer[i];
            if (c == '\n') {
                if (line_len > 0) {
                    line[line_len] = 0;
                    parse_csv_line(line);
                }
                line_len = 0;
            } else if (line_len + 1 < CSV_LINE_MAX) {
                line[line_len++] = c;
            }
        }
    }
    if (bms_attached) {
        transfer->num_bytes = CDC_MAX_TRANSFER;
        usb_host_transfer_submit(transfer);
    }
}

static void client_event_cb(const usb_host_client_event_msg_t *event_msg, void *arg)
{
    (void)arg;
    if (event_msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
        if (bms_attached) {
            return;
        }
        esp_err_t err = usb_host_device_open(client_hdl, event_msg->new_dev.address, &dev_hdl);
        if (err != ESP_OK) {
            return;
        }
        const usb_config_desc_t *config_desc = NULL;
        err = usb_host_get_config_desc(client_hdl, dev_hdl, 1, &config_desc);
        if (err != ESP_OK || !config_desc) {
            bms_reset();
            return;
        }
        bool found = find_cdc_data_interface(config_desc);
        usb_host_free_config_desc(config_desc);
        if (!found) {
            ESP_LOGW(TAG, "no CDC bulk IN interface found");
            bms_reset();
            return;
        }
        err = usb_host_interface_claim(client_hdl, dev_hdl, bms_iface, 0);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "interface claim failed: %s", esp_err_to_name(err));
            bms_reset();
            return;
        }
        err = usb_host_transfer_alloc(CDC_MAX_TRANSFER, 0, &in_transfer);
        if (err != ESP_OK) {
            bms_reset();
            return;
        }
        in_transfer->device_handle = dev_hdl;
        in_transfer->bEndpointAddress = ep_in;
        in_transfer->num_bytes = CDC_MAX_TRANSFER;
        in_transfer->callback = in_cb;
        bms_attached = true;
        ESP_LOGI(TAG, "BMS converter attached: iface %d IN 0x%02X", bms_iface, ep_in);
        usb_host_transfer_submit(in_transfer);
    } else if (event_msg->event == USB_HOST_CLIENT_EVENT_DEV_GONE) {
        if (dev_hdl && event_msg->dev_gone.dev_hdl == dev_hdl) {
            ESP_LOGI(TAG, "BMS device gone");
            bms_reset();
        }
    }
}

static void usb_lib_task(void *arg)
{
    (void)arg;
    uint32_t flags;
    while (1) {
        usb_host_lib_handle_events(portMAX_DELAY, &flags);
    }
}

static void client_task(void *arg)
{
    (void)arg;
    usb_host_client_config_t client_cfg = {
        .is_synchronous = false,
        .max_num_event_msg = 3,
        .async = {
            .client_event_callback = client_event_cb,
            .callback_arg = NULL,
        },
    };
    ESP_ERROR_CHECK(usb_host_client_register(&client_cfg, &client_hdl));
    while (1) {
        usb_host_client_handle_events(client_hdl, portMAX_DELAY);
    }
}

static void can_tx_task(void *arg)
{
    (void)arg;
    uint8_t data[8];
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(250));
        if (!data_valid) {
            continue;
        }
        if (esp_timer_get_time() - last_update_us > 3000000) {
            continue;
        }
        build_status_frame(data);
        mcp_send_0x300(data);
    }
}

void app_main(void)
{
    bool can_ok = mcp_init();
    if (!can_ok) {
        ESP_LOGW(TAG, "CAN offline; USB reading continues without forwarding");
    }

    usb_host_config_t host_cfg = {
        .skip_phy_setup = false,
        .root_port_unpowered = false,
        .intr_flags = 0,
        .enum_filter_cb = NULL,
        .fifo_settings_custom = {0},
        .peripheral_map = BIT(0),
    };
    ESP_ERROR_CHECK(usb_host_install(&host_cfg));
    xTaskCreate(usb_lib_task, "usb_lib", 4096, NULL, CONFIG_USB_BMS_HOST_PRIORITY, NULL);
    xTaskCreate(client_task, "usb_client", 4096, NULL, CONFIG_USB_BMS_HOST_PRIORITY - 1, NULL);
    if (can_ok) {
        xTaskCreate(can_tx_task, "can_tx", 4096, NULL, 5, NULL);
    }
    ESP_LOGI(TAG, "usb-bms-can ready");
}

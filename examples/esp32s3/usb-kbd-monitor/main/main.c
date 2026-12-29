#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "usb/usb_host.h"
#include "usb/usb_types_ch9.h"

#define TAG "usb-kbd-monitor"

#define BOOT_REPORT_LEN 8
#define CTRL_BUF_SIZE (8 + 256)

typedef struct {
    uint8_t modifiers;
    uint8_t keys[6];
} kbd_report_t;

static const char *const modifier_names[8] = {
    "LCTRL", "LSHIFT", "LALT", "LGUI", "RCTRL", "RSHIFT", "RALT", "RGUI",
};

/* HID Usage Page 0x07 (Keyboard/Keypad), indexed by usage ID. */
static const char *const key_names[0x85] = {
    [0x01] = "ErrorRollOver",
    [0x02] = "POSTFail",
    [0x03] = "ErrorUndefined",
    [0x04] = "A", [0x05] = "B", [0x06] = "C", [0x07] = "D",
    [0x08] = "E", [0x09] = "F", [0x0A] = "G", [0x0B] = "H",
    [0x0C] = "I", [0x0D] = "J", [0x0E] = "K", [0x0F] = "L",
    [0x10] = "M", [0x11] = "N", [0x12] = "O", [0x13] = "P",
    [0x14] = "Q", [0x15] = "R", [0x16] = "S", [0x17] = "T",
    [0x18] = "U", [0x19] = "V", [0x1A] = "W", [0x1B] = "X",
    [0x1C] = "Y", [0x1D] = "Z",
    [0x1E] = "1", [0x1F] = "2", [0x20] = "3", [0x21] = "4",
    [0x22] = "5", [0x23] = "6", [0x24] = "7", [0x25] = "8",
    [0x26] = "9", [0x27] = "0",
    [0x28] = "Enter", [0x29] = "Esc", [0x2A] = "Backspace",
    [0x2B] = "Tab", [0x2C] = "Space",
    [0x2D] = "-", [0x2E] = "=", [0x2F] = "[", [0x30] = "]",
    [0x31] = "\\", [0x32] = "#", [0x33] = ";", [0x34] = "'",
    [0x35] = "`", [0x36] = ",", [0x37] = ".", [0x38] = "/",
    [0x39] = "CapsLock",
    [0x3A] = "F1", [0x3B] = "F2", [0x3C] = "F3", [0x3D] = "F4",
    [0x3E] = "F5", [0x3F] = "F6", [0x40] = "F7", [0x41] = "F8",
    [0x42] = "F9", [0x43] = "F10", [0x44] = "F11", [0x45] = "F12",
    [0x46] = "PrintScreen", [0x47] = "ScrollLock", [0x48] = "Pause",
    [0x49] = "Insert", [0x4A] = "Home", [0x4B] = "PageUp",
    [0x4C] = "Delete", [0x4D] = "End", [0x4E] = "PageDown",
    [0x4F] = "Right", [0x50] = "Left", [0x51] = "Down", [0x52] = "Up",
    [0x53] = "NumLock", [0x54] = "KP/", [0x55] = "KP*",
    [0x56] = "KP-", [0x57] = "KP+", [0x58] = "KPEnter",
    [0x59] = "KP1", [0x5A] = "KP2", [0x5B] = "KP3", [0x5C] = "KP4",
    [0x5D] = "KP5", [0x5E] = "KP6", [0x5F] = "KP7", [0x60] = "KP8",
    [0x61] = "KP9", [0x62] = "KP0", [0x63] = "KP.",
};

static void decode_report(const uint8_t *data, kbd_report_t *out)
{
    out->modifiers = data[0];
    memcpy(out->keys, data + 2, sizeof(out->keys));
}

static void log_report(const kbd_report_t *report, const uint8_t *raw)
{
    char line[256];
    size_t pos = 0;
    bool any = false;

    for (int bit = 0; bit < 8; bit++) {
        if (!(report->modifiers & (1u << bit))) {
            continue;
        }
        if (any) {
            pos += (size_t)snprintf(line + pos, sizeof(line) - pos, "+");
        }
        pos += (size_t)snprintf(line + pos, sizeof(line) - pos, "%s",
                                modifier_names[bit]);
        any = true;
    }
    for (int i = 0; i < 6; i++) {
        uint8_t code = report->keys[i];
        if (code == 0) {
            continue;
        }
        if (any) {
            pos += (size_t)snprintf(line + pos, sizeof(line) - pos, " ");
        }
        if (code < (uint8_t)(sizeof(key_names) / sizeof(key_names[0])) &&
            key_names[code] != NULL) {
            pos += (size_t)snprintf(line + pos, sizeof(line) - pos, "%s",
                                    key_names[code]);
        } else {
            pos += (size_t)snprintf(line + pos, sizeof(line) - pos, "0x%02X",
                                    code);
        }
        any = true;
    }
    if (!any) {
        snprintf(line, sizeof(line), "(none)");
    }
    ESP_LOGI(TAG, "keys: %s", line);

#if CONFIG_KBD_MONITOR_LOG_RAW
    ESP_LOGI(TAG, "raw: %02X %02X %02X %02X %02X %02X %02X %02X",
             raw[0], raw[1], raw[2], raw[3], raw[4], raw[5], raw[6], raw[7]);
#endif
}

static kbd_report_t last_report;
static bool have_last;

static void handle_report(const uint8_t *data, size_t len)
{
    if (len < BOOT_REPORT_LEN) {
        return;
    }
    kbd_report_t report;
    decode_report(data, &report);
    if (have_last && report.modifiers == last_report.modifiers &&
        memcmp(report.keys, last_report.keys, sizeof(report.keys)) == 0) {
        return;
    }
    last_report = report;
    have_last = true;
    log_report(&report, data);
}

typedef enum {
    ST_IDLE,
    ST_GET_HID_DESC,
    ST_GET_REPORT_DESC,
    ST_STREAMING,
} usb_stage_t;

static usb_host_client_handle_t client_hdl;
static usb_device_handle_t dev_hdl;
static usb_stage_t stage = ST_IDLE;
static uint8_t hid_iface;
static uint8_t hid_ep;
static uint16_t hid_mps;
static bool iface_claimed;
static usb_transfer_t *ctrl_transfer;
static usb_transfer_t *in_transfer;

static void ctrl_cb(usb_transfer_t *transfer);
static void in_cb(usb_transfer_t *transfer);

static void usb_reset_state(void)
{
    if (iface_claimed && dev_hdl) {
        usb_host_interface_release(client_hdl, dev_hdl, hid_iface);
    }
    iface_claimed = false;
    if (in_transfer) {
        usb_host_transfer_free(in_transfer);
        in_transfer = NULL;
    }
    if (ctrl_transfer) {
        usb_host_transfer_free(ctrl_transfer);
        ctrl_transfer = NULL;
    }
    if (dev_hdl) {
        usb_host_device_close(client_hdl, dev_hdl);
        dev_hdl = NULL;
    }
    stage = ST_IDLE;
    have_last = false;
    memset(&last_report, 0, sizeof(last_report));
}

static esp_err_t submit_get_descriptor(uint16_t desc_type, uint16_t length)
{
    if (!ctrl_transfer) {
        esp_err_t err = usb_host_transfer_alloc(CTRL_BUF_SIZE, 0, &ctrl_transfer);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "ctrl transfer alloc failed: %s", esp_err_to_name(err));
            return err;
        }
    }
    usb_setup_packet_t *setup = (usb_setup_packet_t *)ctrl_transfer->data_buffer;
    memset(ctrl_transfer->data_buffer, 0, CTRL_BUF_SIZE);
    setup->bmRequestType = 0x81; /* device-to-host, interface */
    setup->bRequest = 0x06;      /* GET_DESCRIPTOR */
    setup->wValue = (uint16_t)((desc_type << 8) | 0);
    setup->wIndex = hid_iface;
    setup->wLength = length;
    ctrl_transfer->device_handle = dev_hdl;
    ctrl_transfer->bEndpointAddress = 0;
    ctrl_transfer->num_bytes = 8 + length;
    ctrl_transfer->callback = ctrl_cb;
    return ESP_OK;
}

static void ctrl_cb(usb_transfer_t *transfer)
{
    if (transfer->status != USB_TRANSFER_STATUS_COMPLETED) {
        ESP_LOGW(TAG, "control transfer status %d", (int)transfer->status);
        usb_reset_state();
        return;
    }
    if (stage == ST_GET_HID_DESC) {
        uint16_t report_len = 255;
        int num_desc = transfer->actual_num_bytes >= 6 ? transfer->data_buffer[5] : 0;
        for (int i = 0; i < num_desc && 6 + 3 * i + 3 <= transfer->actual_num_bytes; i++) {
            uint8_t type = transfer->data_buffer[6 + 3 * i];
            uint16_t len = (uint16_t)transfer->data_buffer[7 + 3 * i] |
                           ((uint16_t)transfer->data_buffer[8 + 3 * i] << 8);
            if (type == 0x22) { /* report descriptor */
                report_len = len;
                break;
            }
        }
        if (report_len > 256) {
            report_len = 256;
        }
        ESP_LOGI(TAG, "HID descriptor ok, report descriptor length %d", report_len);
        stage = ST_GET_REPORT_DESC;
        if (submit_get_descriptor(0x22, report_len) == ESP_OK) {
            usb_host_transfer_submit_control(client_hdl, ctrl_transfer);
        } else {
            usb_reset_state();
        }
    } else if (stage == ST_GET_REPORT_DESC) {
        int got = transfer->actual_num_bytes - 8;
        if (got <= 0) {
            ESP_LOGE(TAG, "report descriptor empty");
            usb_reset_state();
            return;
        }
        ESP_LOGI(TAG, "report descriptor received, %d bytes", got);
        esp_err_t err = usb_host_interface_claim(client_hdl, dev_hdl, hid_iface, 0);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "interface claim failed: %s", esp_err_to_name(err));
            usb_reset_state();
            return;
        }
        iface_claimed = true;
        size_t num_bytes = hid_mps;
        if (num_bytes < BOOT_REPORT_LEN) {
            num_bytes = BOOT_REPORT_LEN;
        }
        err = usb_host_transfer_alloc(num_bytes, 0, &in_transfer);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "IN transfer alloc failed: %s", esp_err_to_name(err));
            usb_reset_state();
            return;
        }
        in_transfer->device_handle = dev_hdl;
        in_transfer->bEndpointAddress = hid_ep;
        in_transfer->num_bytes = num_bytes;
        in_transfer->callback = in_cb;
        stage = ST_STREAMING;
        ESP_LOGI(TAG, "HID streaming on iface %d ep 0x%02X mps %d",
                 hid_iface, hid_ep, hid_mps);
        usb_host_transfer_submit(in_transfer);
    }
}

static void in_cb(usb_transfer_t *transfer)
{
    if (transfer->status == USB_TRANSFER_STATUS_COMPLETED &&
        transfer->actual_num_bytes > 0) {
        handle_report(transfer->data_buffer, transfer->actual_num_bytes);
    } else if (transfer->status != USB_TRANSFER_STATUS_COMPLETED) {
        ESP_LOGW(TAG, "IN transfer status %d", (int)transfer->status);
    }
    if (stage == ST_STREAMING) {
        usb_host_transfer_submit(transfer);
    }
}

static bool find_hid_interface(const usb_config_desc_t *config_desc)
{
    int offset = 9; /* config header */
    while (offset + 1 < config_desc->wTotalLength) {
        uint8_t len = config_desc->val[offset];
        uint8_t type = config_desc->val[offset + 1];
        if (len == 0 || offset + len > config_desc->wTotalLength) {
            break;
        }
        if (type == 0x04 && len >= 9 && config_desc->val[offset + 5] == 0x03) {
            uint8_t iface_num = config_desc->val[offset + 2];
            int p = offset + len;
            while (p + 1 < config_desc->wTotalLength) {
                uint8_t elen = config_desc->val[p];
                uint8_t etype = config_desc->val[p + 1];
                if (elen == 0 || p + elen > config_desc->wTotalLength) {
                    break;
                }
                if (etype == 0x04) { /* next interface */
                    break;
                }
                if (etype == 0x05 && elen >= 7) {
                    uint8_t addr = config_desc->val[p + 2];
                    uint8_t attr = config_desc->val[p + 3];
                    uint16_t mps = (uint16_t)config_desc->val[p + 4] |
                                   ((uint16_t)config_desc->val[p + 5] << 8);
                    if ((attr & 0x03) == 0x03 && (addr & 0x80)) { /* interrupt IN */
                        hid_iface = iface_num;
                        hid_ep = addr;
                        hid_mps = mps & 0x07FF;
                        return true;
                    }
                }
                p += elen;
            }
        }
        offset += len;
    }
    return false;
}

static void client_event_cb(const usb_host_client_event_msg_t *event_msg, void *arg)
{
    (void)arg;
    if (event_msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
        if (stage != ST_IDLE) {
            ESP_LOGW(TAG, "device %d attached while busy, ignoring",
                     event_msg->new_dev.address);
            return;
        }
        esp_err_t err = usb_host_device_open(client_hdl, event_msg->new_dev.address,
                                             &dev_hdl);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "device open failed: %s", esp_err_to_name(err));
            return;
        }
        usb_device_info_t info;
        if (usb_host_device_info(dev_hdl, &info) == ESP_OK) {
            ESP_LOGI(TAG, "device %d opened, config %d", info.dev_addr,
                     info.bConfigurationValue);
        }
        const usb_config_desc_t *config_desc = NULL;
        err = usb_host_get_config_desc(client_hdl, dev_hdl, 1, &config_desc);
        if (err != ESP_OK || !config_desc) {
            ESP_LOGE(TAG, "config descriptor fetch failed: %s", esp_err_to_name(err));
            usb_reset_state();
            return;
        }
        bool found = find_hid_interface(config_desc);
        usb_host_free_config_desc(config_desc);
        if (!found) {
            ESP_LOGW(TAG, "no HID interrupt-IN interface found");
            usb_reset_state();
            return;
        }
        stage = ST_GET_HID_DESC;
        if (submit_get_descriptor(0x21, 9) == ESP_OK) {
            usb_host_transfer_submit_control(client_hdl, ctrl_transfer);
        } else {
            usb_reset_state();
        }
    } else if (event_msg->event == USB_HOST_CLIENT_EVENT_DEV_GONE) {
        if (dev_hdl && event_msg->dev_gone.dev_hdl == dev_hdl) {
            ESP_LOGI(TAG, "HID device gone");
            usb_reset_state();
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

void app_main(void)
{
    usb_host_config_t host_cfg = {
        .skip_phy_setup = false,
        .root_port_unpowered = false,
        .intr_flags = 0,
        .enum_filter_cb = NULL,
        .fifo_settings_custom = {0},
        .peripheral_map = BIT(0),
    };
    ESP_ERROR_CHECK(usb_host_install(&host_cfg));
    xTaskCreate(usb_lib_task, "usb_lib", 4096, NULL,
                CONFIG_KBD_MONITOR_HOST_PRIORITY, NULL);
    xTaskCreate(client_task, "usb_client", 4096, NULL,
                CONFIG_KBD_MONITOR_HOST_PRIORITY - 1, NULL);
    ESP_LOGI(TAG, "usb-kbd-monitor ready: plug in a USB HID keyboard");
}

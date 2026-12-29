#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "usb/usb_host.h"
#include "usb/usb_types_ch9.h"

#define TAG "usb-gamepad-servos"

#define SERVO_NUM 4
#define RELAY_NUM 2
#define SERVO_FREQ_HZ 50
#define SERVO_DUTY_BITS 14
#define SERVO_MAX_DUTY ((1 << SERVO_DUTY_BITS) - 1)
#define HID_MAX_AXES 8
#define HID_MAX_BUTTONS 32
#define HID_MAX_USAGES 16
#define HID_MAX_REPORT_LEN 64
#define CTRL_BUF_SIZE (8 + 256)

static const int servo_gpios[SERVO_NUM] = {
    CONFIG_USB_GAMEPAD_SERVO0_GPIO,
    CONFIG_USB_GAMEPAD_SERVO1_GPIO,
    CONFIG_USB_GAMEPAD_SERVO2_GPIO,
    CONFIG_USB_GAMEPAD_SERVO3_GPIO,
};
static const int relay_gpios[RELAY_NUM] = {
    CONFIG_USB_GAMEPAD_RELAY1_GPIO,
    CONFIG_USB_GAMEPAD_RELAY2_GPIO,
};

static bool relay_state[RELAY_NUM];
static float last_axis_norm[SERVO_NUM] = {0.5f, 0.5f, 0.5f, 0.5f};
static bool last_button[HID_MAX_BUTTONS];

/* ------------------------------------------------------------------ */
/* Servos and relays                                                   */
/* ------------------------------------------------------------------ */

static uint32_t servo_duty_for_us(int us)
{
    return (uint32_t)((uint64_t)us * SERVO_FREQ_HZ * (1u << SERVO_DUTY_BITS) / 1000000u);
}

static void servo_set(int idx, float t)
{
    if (t < 0.0f) {
        t = 0.0f;
    } else if (t > 1.0f) {
        t = 1.0f;
    }
    int us = CONFIG_USB_GAMEPAD_SERVO_MIN_US +
             (int)((float)(CONFIG_USB_GAMEPAD_SERVO_MAX_US - CONFIG_USB_GAMEPAD_SERVO_MIN_US) * t);
    uint32_t duty = servo_duty_for_us(us);
    if (duty > SERVO_MAX_DUTY) {
        duty = SERVO_MAX_DUTY;
    }
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)idx, duty);
    if (err == ESP_OK) {
        ledc_update_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)idx);
    }
    last_axis_norm[idx] = t;
}

static void servo_init(void)
{
    ledc_timer_config_t timer_cfg = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = SERVO_DUTY_BITS,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = SERVO_FREQ_HZ,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));
    for (int i = 0; i < SERVO_NUM; i++) {
        ledc_channel_config_t chan_cfg = {
            .gpio_num = servo_gpios[i],
            .speed_mode = LEDC_LOW_SPEED_MODE,
            .channel = (ledc_channel_t)i,
            .timer_sel = LEDC_TIMER_0,
            .duty = servo_duty_for_us(1500),
        };
        ESP_ERROR_CHECK(ledc_channel_config(&chan_cfg));
    }
}

static void relay_set(int idx, bool on)
{
    relay_state[idx] = on;
    int level = on ? (CONFIG_USB_GAMEPAD_RELAY_ACTIVE_HIGH ? 1 : 0)
                   : (CONFIG_USB_GAMEPAD_RELAY_ACTIVE_HIGH ? 0 : 1);
    gpio_set_level((gpio_num_t)relay_gpios[idx], level);
    ESP_LOGI(TAG, "relay %d %s", idx, on ? "ON" : "OFF");
}

static void relay_init(void)
{
    for (int i = 0; i < RELAY_NUM; i++) {
        gpio_config_t cfg = {
            .pin_bit_mask = 1ULL << relay_gpios[i],
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&cfg));
        relay_state[i] = false;
        relay_set(i, false);
    }
}

/* ------------------------------------------------------------------ */
/* HID report descriptor parsing                                       */
/* ------------------------------------------------------------------ */

typedef struct {
    int bit_offset; /* within report payload, report ID byte excluded */
    int size_bits;
    int32_t logical_min;
    int32_t logical_max;
    uint16_t usage_page;
    uint16_t usage;
} hid_field_t;

typedef struct {
    bool has_report_id;
    uint8_t report_id;
    int report_len; /* payload bytes, report ID byte excluded */
    int num_axes;
    int num_buttons;
    hid_field_t axes[HID_MAX_AXES];
    hid_field_t buttons[HID_MAX_BUTTONS];
} hid_map_t;

typedef struct {
    uint16_t usage_page;
    int32_t logical_min;
    int32_t logical_max;
    int report_size;
    int report_count;
    uint8_t report_id;
    uint16_t usages[HID_MAX_USAGES];
    int num_usages;
    int input_bit_offset;
} hid_parser_state_t;

static int32_t sign_extend(uint32_t value, int size_bits)
{
    if (size_bits < 32 && (value & (1u << (size_bits - 1)))) {
        value |= 0xFFFFFFFFu << size_bits;
    }
    return (int32_t)value;
}

static bool is_axis_usage(uint16_t usage)
{
    switch (usage) {
    case 0x30: /* X */
    case 0x31: /* Y */
    case 0x32: /* Z */
    case 0x33: /* Rx */
    case 0x34: /* Ry */
    case 0x35: /* Rz */
    case 0x36: /* Slider */
    case 0x39: /* Hat switch */
        return true;
    default:
        return false;
    }
}

static void hid_handle_input(hid_map_t *map, hid_parser_state_t *st, uint8_t flags)
{
    if (flags & 0x01) { /* constant padding */
        st->input_bit_offset += st->report_size * st->report_count;
        return;
    }
    for (int i = 0; i < st->report_count; i++) {
        uint16_t usage = (i < st->num_usages) ? st->usages[i]
                        : (st->num_usages > 0 ? st->usages[0] : 0);
        hid_field_t field = {
            .bit_offset = st->input_bit_offset,
            .size_bits = st->report_size,
            .logical_min = st->logical_min,
            .logical_max = st->logical_max,
            .usage_page = st->usage_page,
            .usage = usage,
        };
        if (st->usage_page == 0x09 && map->num_buttons < HID_MAX_BUTTONS) {
            map->buttons[map->num_buttons++] = field;
        } else if (st->usage_page == 0x01 && is_axis_usage(usage) &&
                   map->num_axes < HID_MAX_AXES) {
            map->axes[map->num_axes++] = field;
        }
        st->input_bit_offset += st->report_size;
    }
}

static esp_err_t hid_parse_report_desc(const uint8_t *desc, size_t len, hid_map_t *map)
{
    memset(map, 0, sizeof(*map));
    hid_parser_state_t st = {0};
    size_t pos = 0;
    while (pos < len) {
        uint8_t prefix = desc[pos++];
        if (prefix == 0xFE) { /* long item: skip 4 bytes */
            if (pos + 4 > len) {
                return ESP_ERR_INVALID_SIZE;
            }
            pos += 4;
            continue;
        }
        int size_code = prefix & 0x03;
        int item_size = (size_code == 3) ? 4 : size_code;
        if (pos + (size_t)item_size > len) {
            return ESP_ERR_INVALID_SIZE;
        }
        int item_type = (prefix >> 2) & 0x03;
        int tag = (prefix >> 4) & 0x0F;
        uint32_t value = 0;
        for (int i = 0; i < item_size; i++) {
            value |= (uint32_t)desc[pos + i] << (8 * i);
        }
        pos += (size_t)item_size;
        if (item_type == 1) { /* main */
            if (tag == 0x08) { /* Input */
                hid_handle_input(map, &st, (uint8_t)value);
            } else if (tag == 0x09 || tag == 0x0B) { /* Output / Feature */
                /* separate report space; no decode needed */
            }
        } else if (item_type == 2) { /* global */
            switch (tag) {
            case 0x05: st.usage_page = (uint16_t)value; break;
            case 0x15: st.logical_min = sign_extend(value, item_size * 8); break;
            case 0x16: st.logical_max = sign_extend(value, item_size * 8); break;
            case 0x09: st.report_size = (int)value; break;
            case 0x0A: st.report_count = (int)value; break;
            case 0x08:
                st.report_id = (uint8_t)value;
                map->has_report_id = true;
                map->report_id = st.report_id;
                break;
            default: break;
            }
        } else if (item_type == 3) { /* local */
            if (tag == 0x09 && st.num_usages < HID_MAX_USAGES) {
                st.usages[st.num_usages++] = (uint16_t)value;
            }
        }
        if (item_type != 2 && item_type != 3) {
            /* main items consume the local usages */
            st.num_usages = 0;
        }
    }
    map->report_len = (st.input_bit_offset + 7) / 8;
    if (map->report_len <= 0 || map->report_len > HID_MAX_REPORT_LEN) {
        return ESP_ERR_INVALID_SIZE;
    }
    if (map->num_axes == 0 && map->num_buttons == 0) {
        return ESP_ERR_INVALID_STATE;
    }
    ESP_LOGI(TAG, "HID map: %d axes, %d buttons, report_len %d, report_id %s",
             map->num_axes, map->num_buttons, map->report_len,
             map->has_report_id ? "present" : "none");
    return ESP_OK;
}

static int32_t hid_extract_bits(const uint8_t *data, int bit_offset, int size_bits,
                                int32_t logical_min)
{
    uint32_t value = 0;
    for (int i = 0; i < size_bits; i++) {
        int bit = bit_offset + i;
        if (data[bit / 8] & (1u << (bit % 8))) {
            value |= 1u << i;
        }
    }
    if (logical_min < 0) {
        value = (uint32_t)sign_extend(value, size_bits);
    }
    return (int32_t)value;
}

static float axis_normalize(const hid_field_t *field, int32_t raw)
{
    if (field->logical_max <= field->logical_min) {
        return 0.5f;
    }
    float t = (float)(raw - field->logical_min) /
              (float)(field->logical_max - field->logical_min);
    if (t < 0.0f) {
        return 0.0f;
    }
    if (t > 1.0f) {
        return 1.0f;
    }
    return t;
}

static hid_map_t g_hid_map;

static void apply_report(const uint8_t *data, int len)
{
    const hid_map_t *map = &g_hid_map;
    const uint8_t *payload = data;
    if (map->has_report_id) {
        if (len < 1 || data[0] != map->report_id) {
            return;
        }
        payload++;
        len--;
    }
    if (len < map->report_len) {
        return;
    }
    for (int i = 0; i < map->num_axes && i < SERVO_NUM; i++) {
        int32_t raw = hid_extract_bits(payload, map->axes[i].bit_offset,
                                       map->axes[i].size_bits, map->axes[i].logical_min);
        float t = axis_normalize(&map->axes[i], raw);
        if (fabsf(t - last_axis_norm[i]) > 0.002f) {
            servo_set(i, t);
        }
    }
    for (int i = 0; i < map->num_buttons; i++) {
        bool pressed = hid_extract_bits(payload, map->buttons[i].bit_offset,
                                        map->buttons[i].size_bits, 0) != 0;
        if (pressed && !last_button[i] && i < RELAY_NUM) {
            relay_set(i, !relay_state[i]);
        }
        last_button[i] = pressed;
    }
#if CONFIG_USB_GAMEPAD_LOG_REPORTS
    ESP_LOGI(TAG, "report: axes %d buttons %d", map->num_axes, map->num_buttons);
#endif
}

/* ------------------------------------------------------------------ */
/* USB host: HID device bring-up and report streaming                  */
/* ------------------------------------------------------------------ */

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
    memset(&g_hid_map, 0, sizeof(g_hid_map));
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
        /* HID descriptor: first entry list gives the report descriptor length */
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
        if (got <= 0 || hid_parse_report_desc(transfer->data_buffer + 8, (size_t)got,
                                              &g_hid_map) != ESP_OK) {
            ESP_LOGE(TAG, "report descriptor parse failed");
            usb_reset_state();
            return;
        }
        esp_err_t err = usb_host_interface_claim(client_hdl, dev_hdl, hid_iface, 0);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "interface claim failed: %s", esp_err_to_name(err));
            usb_reset_state();
            return;
        }
        iface_claimed = true;
        int report_bytes = g_hid_map.report_len + (g_hid_map.has_report_id ? 1 : 0);
        int num_bytes = ((report_bytes + hid_mps - 1) / hid_mps) * hid_mps;
        if (num_bytes < hid_mps) {
            num_bytes = hid_mps;
        }
        err = usb_host_transfer_alloc((size_t)num_bytes, 0, &in_transfer);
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
        ESP_LOGI(TAG, "HID streaming on iface %d ep 0x%02X mps %d", hid_iface, hid_ep, hid_mps);
        usb_host_transfer_submit(in_transfer);
    }
}

static void in_cb(usb_transfer_t *transfer)
{
    if (transfer->status == USB_TRANSFER_STATUS_COMPLETED && transfer->actual_num_bytes > 0) {
        apply_report(transfer->data_buffer, transfer->actual_num_bytes);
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
    while (offset < config_desc->wTotalLength) {
        uint8_t len = config_desc->val[offset];
        uint8_t type = config_desc->val[offset + 1];
        if (len == 0 || offset + len > config_desc->wTotalLength) {
            break;
        }
        if (type == 0x04 && len >= 9 && config_desc->val[offset + 5] == 0x03) {
            uint8_t iface_num = config_desc->val[offset + 2];
            int p = offset + len;
            while (p < config_desc->wTotalLength) {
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
            ESP_LOGW(TAG, "device %d attached while busy, ignoring", event_msg->new_dev.address);
            return;
        }
        esp_err_t err = usb_host_device_open(client_hdl, event_msg->new_dev.address, &dev_hdl);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "device open failed: %s", esp_err_to_name(err));
            return;
        }
        usb_device_info_t info;
        if (usb_host_device_info(dev_hdl, &info) == ESP_OK) {
            ESP_LOGI(TAG, "device %d opened, config %d", info.dev_addr, info.bConfigurationValue);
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
    servo_init();
    relay_init();

    usb_host_config_t host_cfg = {
        .skip_phy_setup = false,
        .root_port_unpowered = false,
        .intr_flags = 0,
        .enum_filter_cb = NULL,
        .fifo_settings_custom = {0},
        .peripheral_map = BIT(0),
    };
    ESP_ERROR_CHECK(usb_host_install(&host_cfg));
    xTaskCreate(usb_lib_task, "usb_lib", 4096, NULL, CONFIG_USB_GAMEPAD_HOST_PRIORITY, NULL);
    xTaskCreate(client_task, "usb_client", 4096, NULL, CONFIG_USB_GAMEPAD_HOST_PRIORITY - 1, NULL);
    ESP_LOGI(TAG, "usb-gamepad-servos ready: plug in a USB HID gamepad");
}

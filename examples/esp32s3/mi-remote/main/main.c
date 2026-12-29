#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

#include "esp_hid_common.h"
#include "esp_hidh.h"
#include "esp_hidh_nimble.h"

#define TAG "mi-remote"

typedef struct {
    uint8_t addr[6];
    uint8_t addr_type;
    int8_t rssi;
    uint16_t appearance;
    char name[32];
    bool name_match;
} scan_entry_t;

static scan_entry_t scan_entries[CONFIG_MI_REMOTE_MAX_DEVICES];
static int scan_entry_count;
static bool scanning;
static bool connected_any;
static uint8_t last_keys[6];

static void print_hex(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        printf("%02x", data[i]);
    }
}

static const char *key_name(uint8_t code)
{
    static const struct { uint8_t code; const char *name; } table[] = {
        {0x04, "A"}, {0x05, "B"}, {0x06, "C"}, {0x07, "D"},
        {0x08, "E"}, {0x09, "F"}, {0x0A, "G"}, {0x0B, "H"},
        {0x0C, "I"}, {0x0D, "J"}, {0x0E, "K"}, {0x0F, "L"},
        {0x10, "M"}, {0x11, "N"}, {0x12, "O"}, {0x13, "P"},
        {0x14, "Q"}, {0x15, "R"}, {0x16, "S"}, {0x17, "T"},
        {0x18, "U"}, {0x19, "V"}, {0x1A, "W"}, {0x1B, "X"},
        {0x1C, "Y"}, {0x1D, "Z"},
        {0x1E, "1"}, {0x1F, "2"}, {0x20, "3"}, {0x21, "4"},
        {0x22, "5"}, {0x23, "6"}, {0x24, "7"}, {0x25, "8"},
        {0x26, "9"}, {0x27, "0"},
        {0x28, "ENTER"}, {0x29, "ESC"}, {0x2A, "BACKSPACE"},
        {0x2B, "TAB"}, {0x2C, "SPACE"},
        {0x39, "CAPS"}, {0x4F, "RIGHT"}, {0x50, "LEFT"},
        {0x51, "DOWN"}, {0x52, "UP"},
        {0xE0, "LCTRL"}, {0xE1, "LSHIFT"}, {0xE2, "LALT"},
        {0xE3, "LGUI"}, {0xE4, "RCTRL"}, {0xE5, "RSHIFT"},
        {0xE6, "RALT"}, {0xE7, "RGUI"},
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (table[i].code == code) {
            return table[i].name;
        }
    }
    return NULL;
}

static void decode_keyboard_report(const uint8_t *data, size_t len)
{
    if (len < 8) {
        return;
    }
    uint8_t mods = data[0];
    if (mods != 0 || memcmp(data + 2, last_keys, 6) != 0) {
        printf("keys: mods=0x%02x", mods);
        for (int i = 0; i < 6; i++) {
            if (data[2 + i] != 0) {
                const char *name = key_name(data[2 + i]);
                printf(" %s(0x%02x)", name ? name : "?", data[2 + i]);
            }
        }
        printf("\n");
        memcpy(last_keys, data + 2, 6);
    }
}

static void hidh_callback(void *handler_args, esp_event_base_t base, int32_t id,
                          void *event_data)
{
    (void)handler_args;
    (void)base;
    esp_hidh_event_t event = (esp_hidh_event_t)id;
    esp_hidh_event_data_t *param = (esp_hidh_event_data_t *)event_data;

    switch (event) {
    case ESP_HIDH_OPEN_EVENT:
        if (param->open.status == ESP_OK) {
            const uint8_t *bda = esp_hidh_dev_bda_get(param->open.dev);
            ESP_LOGI(TAG, "OPEN %02x:%02x:%02x:%02x:%02x:%02x name=%s",
                     bda[5], bda[4], bda[3], bda[2], bda[1], bda[0],
                     esp_hidh_dev_name_get(param->open.dev));
            connected_any = true;
        } else {
            ESP_LOGE(TAG, "OPEN failed status=%s", esp_err_to_name(param->open.status));
        }
        break;
    case ESP_HIDH_INPUT_EVENT: {
        printf("input usage=%s map=%u id=%u len=%u data=",
               esp_hid_usage_str(param->input.usage), param->input.map_index,
               param->input.report_id, param->input.length);
        print_hex(param->input.data, param->input.length);
        printf("\n");
        if (param->input.usage == ESP_HID_USAGE_KEYBOARD) {
            decode_keyboard_report(param->input.data, param->input.length);
        }
        break;
    }
    case ESP_HIDH_BATTERY_EVENT:
        ESP_LOGI(TAG, "battery %d%%", param->battery.level);
        break;
    case ESP_HIDH_CLOSE_EVENT: {
        const uint8_t *bda = esp_hidh_dev_bda_get(param->close.dev);
        if (bda) {
            ESP_LOGI(TAG, "CLOSE %02x:%02x:%02x:%02x:%02x:%02x reason=%d",
                     bda[5], bda[4], bda[3], bda[2], bda[1], bda[0],
                     param->close.reason);
        }
        connected_any = false;
        esp_hidh_dev_free(param->close.dev);
        break;
    }
    default:
        ESP_LOGI(TAG, "event %d", (int)event);
        break;
    }
}

static int scan_result_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    if (event->type == BLE_GAP_EVENT_DISC_COMPLETE) {
        scanning = false;
        return 0;
    }
    if (event->type != BLE_GAP_EVENT_DISC) {
        return 0;
    }
    const struct ble_gap_disc_desc *desc = &event->disc;
    bool hid = false;
    uint16_t appearance = 0;
    char name[32] = {0};
    const uint8_t *pdu = desc->data;
    size_t pdu_len = desc->length_data;
    while (pdu_len > 1) {
        uint8_t field_len = pdu[0];
        uint8_t field_type = pdu[1];
        if (field_len < 1 || field_len > pdu_len - 1) {
            break;
        }
        if (field_type == 0x19 && field_len >= 3) {
            appearance = pdu[2] | (pdu[3] << 8);
        } else if ((field_type == 0x02 || field_type == 0x03) && field_len >= 3) {
            for (size_t i = 2; i + 1 < 1 + field_len; i += 2) {
                if (pdu[i] == 0x12 && pdu[i + 1] == 0x18) {
                    hid = true;
                }
            }
        } else if ((field_type == 0x08 || field_type == 0x09) &&
                   field_len >= 2 && name[0] == 0) {
            size_t copy = field_len - 1 < sizeof(name) - 1 ? field_len - 1
                                                           : sizeof(name) - 1;
            memcpy(name, pdu + 2, copy);
            name[copy] = 0;
        }
        pdu += 1 + field_len;
        pdu_len -= 1 + field_len;
    }
    if (!hid && appearance != 0) {
        return 0;
    }
    if (!hid) {
        return 0;
    }
    if (scan_entry_count >= CONFIG_MI_REMOTE_MAX_DEVICES) {
        return 0;
    }
    for (int i = 0; i < scan_entry_count; i++) {
        if (memcmp(scan_entries[i].addr, desc->addr.val, 6) == 0) {
            scan_entries[i].rssi = desc->rssi;
            return 0;
        }
    }
    scan_entry_t *entry = &scan_entries[scan_entry_count++];
    memcpy(entry->addr, desc->addr.val, 6);
    entry->addr_type = desc->addr.type;
    entry->rssi = desc->rssi;
    entry->appearance = appearance;
    strlcpy(entry->name, name, sizeof(entry->name));
    entry->name_match = CONFIG_MI_REMOTE_NAME_FILTER[0] != 0 &&
                        strstr(entry->name, CONFIG_MI_REMOTE_NAME_FILTER) != NULL;
    ESP_LOGI(TAG, "scan: %02x:%02x:%02x:%02x:%02x:%02x type=%d rssi=%d appearance=0x%04x name=%s",
             entry->addr[5], entry->addr[4], entry->addr[3], entry->addr[2],
             entry->addr[1], entry->addr[0], entry->addr_type, entry->rssi,
             entry->appearance, entry->name);
    return 0;
}

static void bridge_task(void *arg)
{
    (void)arg;
    while (1) {
        if (connected_any) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        scan_entry_count = 0;
        struct ble_gap_disc_params params = {0};
        params.filter_duplicates = 1;
        params.passive = 0;
        params.itvl = 0x0060;
        params.window = 0x0030;
        params.filter_policy = 0;
        params.limited = 0;
        int rc = ble_gap_disc(BLE_OWN_ADDR_PUBLIC, CONFIG_MI_REMOTE_SCAN_SECONDS * 1000,
                              &params, scan_result_cb, NULL);
        if (rc == 0) {
            scanning = true;
            while (scanning) {
                vTaskDelay(pdMS_TO_TICKS(200));
            }
        } else {
            ESP_LOGW(TAG, "scan start failed rc=%d", rc);
        }
        if (scan_entry_count > 0) {
            scan_entry_t *best = &scan_entries[0];
            for (int i = 1; i < scan_entry_count; i++) {
                if ((scan_entries[i].name_match && !best->name_match) ||
                    (scan_entries[i].name_match == best->name_match &&
                     scan_entries[i].rssi > best->rssi)) {
                    best = &scan_entries[i];
                }
            }
            ESP_LOGI(TAG, "connecting to %s", best->name[0] ? best->name : "(unnamed)");
            esp_hidh_dev_open(best->addr, ESP_HID_TRANSPORT_BLE, best->addr_type);
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_MI_REMOTE_RESCAN_DELAY_S * 1000));
    }
}

static void nimble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void ble_store_config_init(void);

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    esp_hidh_config_t config = {
        .callback = hidh_callback,
        .event_stack_size = 4096,
        .callback_arg = NULL,
    };
    ESP_ERROR_CHECK(esp_hidh_init(&config));

    ble_store_config_init();
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    nimble_port_freertos_init(nimble_host_task);
    vTaskDelay(pdMS_TO_TICKS(200));

    uint8_t own_addr_type = 0;
    uint8_t addr_val[6] = {0};
    if (ble_hs_id_infer_auto(0, &own_addr_type) == 0 &&
        ble_hs_id_copy_addr(own_addr_type, addr_val, NULL) == 0) {
        ESP_LOGI(TAG, "own address %02x:%02x:%02x:%02x:%02x:%02x",
                 addr_val[5], addr_val[4], addr_val[3], addr_val[2],
                 addr_val[1], addr_val[0]);
    }

    xTaskCreate(bridge_task, "mi-remote", 4096, NULL, 2, NULL);
    ESP_LOGI(TAG, "mi-remote ready: scanning for BLE HID remotes");
}

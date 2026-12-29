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

#define TAG "bt-bridge"
#define HID_SERVICE_UUID 0x1812

typedef struct {
    uint8_t addr[6];
    uint8_t addr_type;
    int8_t rssi;
    uint16_t appearance;
    bool is_hid;
} scan_entry_t;

static scan_entry_t scan_entries[CONFIG_BT_BRIDGE_MAX_DEVICES];
static int scan_entry_count;
static bool scanning;
static bool connected_any;

static void print_hex(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        printf("%02x", data[i]);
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
    if (scan_entry_count >= CONFIG_BT_BRIDGE_MAX_DEVICES) {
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
    entry->is_hid = true;
    ESP_LOGI(TAG, "scan: %02x:%02x:%02x:%02x:%02x:%02x type=%d rssi=%d appearance=0x%04x",
             entry->addr[5], entry->addr[4], entry->addr[3], entry->addr[2],
             entry->addr[1], entry->addr[0], entry->addr_type, entry->rssi,
             entry->appearance);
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
        int rc = ble_gap_disc(BLE_OWN_ADDR_PUBLIC, CONFIG_BT_BRIDGE_SCAN_SECONDS * 1000,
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
                if (scan_entries[i].rssi > best->rssi) {
                    best = &scan_entries[i];
                }
            }
            ESP_LOGI(TAG, "connecting to strongest HID device");
            esp_hidh_dev_open(best->addr, ESP_HID_TRANSPORT_BLE, best->addr_type);
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_BT_BRIDGE_RESCAN_DELAY_S * 1000));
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

    xTaskCreate(bridge_task, "bt-bridge", 4096, NULL, 2, NULL);
    ESP_LOGI(TAG, "bt-bridge ready: scanning for BLE HID devices");
}

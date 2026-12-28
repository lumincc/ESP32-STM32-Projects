#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "nimble/ble.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "dht11_ble";

extern void ble_store_config_init(void);

/* DHT11: host pulls the line low for 18 ms, releases it, then reads
 * 40 bits. A bit is a low pulse followed by a short high pulse
 * (~28 us, value 0) or a long high pulse (~70 us, value 1). */
static bool wait_for_level(gpio_num_t gpio, int level, int timeout_us)
{
    int64_t start = esp_timer_get_time();
    while (gpio_get_level(gpio) != level) {
        if (esp_timer_get_time() - start > timeout_us) {
            return false;
        }
    }
    return true;
}

static bool dht11_read(gpio_num_t gpio, uint8_t *data)
{
    ESP_ERROR_CHECK(gpio_set_direction(gpio, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(gpio, 0));
    vTaskDelay(pdMS_TO_TICKS(18));
    ESP_ERROR_CHECK(gpio_set_level(gpio, 1));
    usleep(30);
    ESP_ERROR_CHECK(gpio_set_direction(gpio, GPIO_MODE_INPUT));
    if (!wait_for_level(gpio, 0, 200)) {
        return false;
    }
    if (!wait_for_level(gpio, 1, 200)) {
        return false;
    }
    for (int i = 0; i < 40; i++) {
        if (!wait_for_level(gpio, 0, 200)) {
            return false;
        }
        int64_t start = esp_timer_get_time();
        if (!wait_for_level(gpio, 1, 200)) {
            return false;
        }
        int64_t high_us = esp_timer_get_time() - start;
        data[i / 8] = (data[i / 8] << 1) | (high_us > 50 ? 1 : 0);
    }
    uint8_t sum = data[0] + data[1] + data[2] + data[3];
    return sum == data[4];
}

static const ble_uuid16_t svc_uuid = BLE_UUID16_INIT(0x1234);
static const ble_uuid16_t chr_uuid = BLE_UUID16_INIT(0x5678);
static uint16_t chr_val_handle;
static uint8_t own_addr_type;
static uint16_t conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool subscribed = false;
static char last_value[32] = "no data";

static int chr_access(uint16_t conn_handle, uint16_t attr_handle,
                      struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        return os_mbuf_append(ctxt->om, last_value,
                              strlen(last_value)) == 0
                   ? 0
                   : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def gatt_svcs[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &svc_uuid.u,
     .characteristics =
         (struct ble_gatt_chr_def[]){
             {.uuid = &chr_uuid.u,
              .access_cb = chr_access,
              .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
              .val_handle = &chr_val_handle},
             {0}}},
    {0},
};

static void start_advertising(void);
static int gap_event(struct ble_gap_event *event, void *arg);

static void start_advertising(void)
{
    int rc;
    struct ble_hs_adv_fields adv_fields = {0};
    struct ble_hs_adv_fields rsp_fields = {0};
    struct ble_gap_adv_params adv_params = {0};

    adv_fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    const char *name = CONFIG_DHT11_BLE_DEVICE_NAME;
    adv_fields.name = (uint8_t *)name;
    adv_fields.name_len = strlen(name);
    adv_fields.name_is_complete = 1;
    adv_fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;
    adv_fields.tx_pwr_lvl_is_present = 1;

    if ((rc = ble_gap_adv_set_fields(&adv_fields)) != 0) {
        ESP_LOGE(TAG, "Failed to set advertising data, error %d", rc);
        return;
    }
    rsp_fields.adv_itvl = BLE_GAP_ADV_ITVL_MS(500);
    rsp_fields.adv_itvl_is_present = 1;
    if ((rc = ble_gap_adv_rsp_set_fields(&rsp_fields)) != 0) {
        ESP_LOGE(TAG, "Failed to set scan response data, error %d", rc);
        return;
    }
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    adv_params.itvl_min = BLE_GAP_ADV_ITVL_MS(500);
    adv_params.itvl_max = BLE_GAP_ADV_ITVL_MS(510);
    if ((rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER,
                                &adv_params,
                                gap_event, NULL)) != 0) {
        ESP_LOGE(TAG, "Failed to start advertising, error %d", rc);
        return;
    }
    ESP_LOGI(TAG, "Advertising started as \"%s\"", name);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) {
            ESP_LOGI(TAG, "Connection failed, status %d; re-advertising",
                     event->connect.status);
            start_advertising();
        } else {
            conn_handle = event->connect.conn_handle;
            ESP_LOGI(TAG, "Connected, conn_handle %d", conn_handle);
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "Disconnected, reason %d", event->disconnect.reason);
        conn_handle = BLE_HS_CONN_HANDLE_NONE;
        subscribed = false;
        start_advertising();
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == chr_val_handle) {
            subscribed = event->subscribe.cur_notify;
            ESP_LOGI(TAG, "Subscribe notify=%d", subscribed);
        }
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        start_advertising();
        break;
    default:
        break;
    }
    return 0;
}

static void on_stack_sync(void)
{
    if (ble_hs_util_ensure_addr(0) != 0) {
        ESP_LOGE(TAG, "No available BT address");
        return;
    }
    if (ble_hs_id_infer_auto(0, &own_addr_type) != 0) {
        ESP_LOGE(TAG, "Failed to infer address type");
        return;
    }
    start_advertising();
}

static void on_stack_reset(int reason)
{
    ESP_LOGI(TAG, "NimBLE stack reset, reason %d", reason);
}

static void gatt_register_cb(struct ble_gatt_register_ctxt *ctxt,
                             void *arg)
{
    (void)arg;
    char buf[BLE_UUID_STR_LEN];
    switch (ctxt->op) {
    case BLE_GATT_REGISTER_OP_SVC:
        ESP_LOGD(TAG, "Registered service %s, handle %d",
                 ble_uuid_to_str(ctxt->svc.svc_def->uuid, buf),
                 ctxt->svc.handle);
        break;
    case BLE_GATT_REGISTER_OP_CHR:
        ESP_LOGD(TAG, "Registered characteristic %s, def_handle %d "
                 "val_handle %d",
                 ble_uuid_to_str(ctxt->chr.chr_def->uuid, buf),
                 ctxt->chr.def_handle, ctxt->chr.val_handle);
        break;
    default:
        assert(0);
        break;
    }
}

static void nimble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void sample_task(void *param)
{
    (void)param;
    ESP_ERROR_CHECK(gpio_set_pull_mode(CONFIG_DHT11_GPIO,
                                       GPIO_PULLUP_ONLY));
    while (1) {
        uint8_t data[5] = {0};
        if (dht11_read(CONFIG_DHT11_GPIO, data)) {
            float humidity = data[0] + data[1] / 10.0f;
            float temp = data[2] + data[3] / 10.0f;
            snprintf(last_value, sizeof(last_value),
                     "hum=%.1f,temp=%.1f", humidity, temp);
            ESP_LOGI(TAG, "DHT11 GPIO %d: humidity %.1f%%, temp %.1f C",
                     CONFIG_DHT11_GPIO, humidity, temp);
            if (subscribed && conn_handle != BLE_HS_CONN_HANDLE_NONE) {
                struct os_mbuf *om = ble_hs_mbuf_from_flat(
                    last_value, strlen(last_value));
                if (om != NULL) {
                    int rc = ble_gatts_notify_custom(conn_handle,
                                                     chr_val_handle, om);
                    if (rc != 0) {
                        ESP_LOGW(TAG, "Notify failed, error %d", rc);
                    }
                }
            }
        } else {
            ESP_LOGW(TAG, "DHT11 read failed on GPIO %d",
                     CONFIG_DHT11_GPIO);
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_DHT11_SAMPLE_INTERVAL_MS));
    }
}

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "NVS flash init failed, error %d", ret);
        return;
    }
    ret = nimble_port_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "NimBLE stack init failed, error %d", ret);
        return;
    }
    ble_svc_gap_init();
    if (ble_svc_gap_device_name_set(CONFIG_DHT11_BLE_DEVICE_NAME) != 0) {
        ESP_LOGE(TAG, "Failed to set device name");
        nimble_port_deinit();
        return;
    }
    ble_svc_gatt_init();
    if (ble_gatts_count_cfg(gatt_svcs) != 0 ||
        ble_gatts_add_svcs(gatt_svcs) != 0) {
        ESP_LOGE(TAG, "Failed to add GATT services");
        nimble_port_deinit();
        return;
    }
    ble_hs_cfg.reset_cb = on_stack_reset;
    ble_hs_cfg.sync_cb = on_stack_sync;
    ble_hs_cfg.gatts_register_cb = gatt_register_cb;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_store_config_init();
    nimble_port_freertos_init(nimble_host_task);
    xTaskCreate(sample_task, "dht11_sample", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "DHT11 BLE ready: GPIO %d, every %d ms",
             CONFIG_DHT11_GPIO, CONFIG_DHT11_SAMPLE_INTERVAL_MS);
}

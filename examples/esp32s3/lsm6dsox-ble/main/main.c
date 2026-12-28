#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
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

static const char *TAG = "lsm6dsox_ble";

extern void ble_store_config_init(void);

#define REG_WHO_AM_I 0x0F
#define REG_CTRL1 0x10
#define REG_CTRL2 0x11
#define REG_CTRL3 0x12
#define REG_CTRL4 0x13
#define REG_OUTX_L 0x28
#define TIMEOUT_MS 1000

#define ACC_SCALE 0.000122f
#define GYRO_SCALE 0.000122f

static i2c_master_dev_handle_t dev_handle;

static esp_err_t reg_read(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(dev_handle, &reg, 1, data, len,
                                       TIMEOUT_MS / portTICK_PERIOD_MS);
}

static esp_err_t reg_write(uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = {reg, value};
    return i2c_master_transmit(dev_handle, buf, sizeof(buf),
                               TIMEOUT_MS / portTICK_PERIOD_MS);
}

static uint16_t crc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ ((crc & 1) ? 0xA001 : 0);
        }
    }
    return crc;
}

static void madgwick_update(float ax, float ay, float az, float gx,
                            float gy, float gz, float dt, float *q)
{
    float norm = sqrtf(ax * ax + ay * ay + az * az);
    if (norm < 1e-6f) {
        return;
    }
    ax /= norm;
    ay /= norm;
    az /= norm;
    float q0 = q[0], q1 = q[1], q2 = q[2], q3 = q[3];
    float gx_rad = gx * 0.0174533f, gy_rad = gy * 0.0174533f,
          gz_rad = gz * 0.0174533f;
    float dq0 = 0.5f * (-q1 * gx_rad - q2 * gy_rad - q3 * gz_rad);
    float dq1 = 0.5f * (q0 * gx_rad + q2 * gz_rad - q3 * gy_rad);
    float dq2 = 0.5f * (q0 * gy_rad - q1 * gz_rad + q3 * gx_rad);
    float dq3 = 0.5f * (q0 * gz_rad + q1 * gy_rad - q2 * gx_rad);
    q[0] = q0 + dq0 * dt;
    q[1] = q1 + dq1 * dt;
    q[2] = q2 + dq2 * dt;
    q[3] = q3 + dq3 * dt;
    float n = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] +
                    q[3] * q[3]);
    if (n > 1e-6f) {
        q[0] /= n;
        q[1] /= n;
        q[2] /= n;
        q[3] /= n;
    }
}

static const ble_uuid16_t svc_uuid = BLE_UUID16_INIT(0x1234);
static const ble_uuid16_t chr_uuid = BLE_UUID16_INIT(0x5678);
static uint16_t chr_val_handle;
static uint8_t own_addr_type;
static uint16_t conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool subscribed = false;
static char last_value[64] = "no data";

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
    const char *name = CONFIG_LSM6DSOX_BLE_DEVICE_NAME;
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
                                &adv_params, gap_event, NULL)) != 0) {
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
            start_advertising();
        } else {
            conn_handle = event->connect.conn_handle;
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        conn_handle = BLE_HS_CONN_HANDLE_NONE;
        subscribed = false;
        start_advertising();
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == chr_val_handle) {
            subscribed = event->subscribe.cur_notify;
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
    float q[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    float dt = CONFIG_LSM6DSOX_SAMPLE_INTERVAL_MS / 1000.0f;
    while (1) {
        uint8_t raw[12];
        if (reg_read(REG_OUTX_L, raw, sizeof(raw)) != ESP_OK) {
            ESP_LOGW(TAG, "LSM6DSOX read failed");
            vTaskDelay(pdMS_TO_TICKS(CONFIG_LSM6DSOX_SAMPLE_INTERVAL_MS));
            continue;
        }
        float ax = ((int16_t)(raw[1] << 8 | raw[0])) * ACC_SCALE;
        float ay = ((int16_t)(raw[3] << 8 | raw[2])) * ACC_SCALE;
        float az = ((int16_t)(raw[5] << 8 | raw[4])) * ACC_SCALE;
        float gx = ((int16_t)(raw[7] << 8 | raw[6])) * GYRO_SCALE;
        float gy = ((int16_t)(raw[9] << 8 | raw[8])) * GYRO_SCALE;
        float gz = ((int16_t)(raw[11] << 8 | raw[10])) * GYRO_SCALE;
        madgwick_update(ax, ay, az, gx, gy, gz, dt, q);
        float roll = atan2f(q[1] * q[3] + q[0] * q[2],
                            0.5f - q[1] * q[1] - q[2] * q[2]) *
                    57.29578f;
        float pitch = -asin(2.0f * (q[1] * q[2] + q[0] * q[3])) *
                     57.29578f;
        float yaw = atan2f(q[1] * q[2] + q[0] * q[3],
                           0.5f - q[1] * q[1] - q[3] * q[3]) *
                   57.29578f;
        uint8_t payload[5] = {
            (uint8_t)roll, (uint8_t)pitch, (uint8_t)yaw,
            (uint8_t)(roll * 100.0f), (uint8_t)(pitch * 100.0f)};
        uint16_t crc = crc16(payload, sizeof(payload));
        snprintf(last_value, sizeof(last_value),
                 "roll=%.1f,pitch=%.1f,yaw=%.1f,crc=%04X", roll, pitch,
                 yaw, crc);
        ESP_LOGI(TAG, "%s", last_value);
        if (subscribed && conn_handle != BLE_HS_CONN_HANDLE_NONE) {
            struct os_mbuf *om = ble_hs_mbuf_from_flat(last_value,
                                                       strlen(last_value));
            if (om != NULL) {
                int rc = ble_gatts_notify_custom(conn_handle,
                                                 chr_val_handle, om);
                if (rc != 0) {
                    ESP_LOGW(TAG, "Notify failed, error %d", rc);
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_LSM6DSOX_SAMPLE_INTERVAL_MS));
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
    if (ble_svc_gap_device_name_set(CONFIG_LSM6DSOX_BLE_DEVICE_NAME) != 0) {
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

    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_LSM6DSOX_SDA_GPIO,
        .scl_io_num = CONFIG_LSM6DSOX_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));
    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_LSM6DSOX_I2C_ADDR,
        .scl_speed_hz = CONFIG_LSM6DSOX_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &dev_handle));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_LSM6DSOX_INT_GPIO,
                                       GPIO_MODE_INPUT));
    uint8_t who = 0;
    ESP_ERROR_CHECK(reg_read(REG_WHO_AM_I, &who, 1));
    ESP_LOGI(TAG, "WHO_AM_I=0x%02X (expect 0x%02X), addr 0x%02X",
             who, 0x70, CONFIG_LSM6DSOX_I2C_ADDR);
    ESP_ERROR_CHECK(reg_write(REG_CTRL1, 0x40));
    ESP_ERROR_CHECK(reg_write(REG_CTRL2, 0x40));
    ESP_ERROR_CHECK(reg_write(REG_CTRL3, 0x04));
    ESP_ERROR_CHECK(reg_write(REG_CTRL4, 0x20));
    xTaskCreate(sample_task, "imu_sample", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "LSM6DSOX BLE ready: every %d ms",
             CONFIG_LSM6DSOX_SAMPLE_INTERVAL_MS);
}

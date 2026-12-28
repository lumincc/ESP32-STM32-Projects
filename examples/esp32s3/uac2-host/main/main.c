#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "usb/usb_host.h"
#include "usb/usb_types_ch9.h"

static const char *TAG = "uac2-host";

#define MAX_DEV_ADDR 128
#define CLIENT_EVENT_MSG 5

static usb_host_client_handle_t client_handle;
static bool pending_new[MAX_DEV_ADDR];

static void client_event_cb(const usb_host_client_event_msg_t *event_msg,
                            void *arg)
{
    (void)arg;
    switch (event_msg->event) {
    case USB_HOST_CLIENT_EVENT_NEW_DEV:
        if (event_msg->new_dev.address < MAX_DEV_ADDR) {
            pending_new[event_msg->new_dev.address] = true;
        }
        break;
    case USB_HOST_CLIENT_EVENT_DEV_GONE:
        if (event_msg->dev_gone.dev_hdl) {
            ESP_LOGI(TAG, "Device gone (handle %p)",
                     (void *)event_msg->dev_gone.dev_hdl);
        }
        break;
    default:
        ESP_LOGW(TAG, "Unsupported client event %d", event_msg->event);
        break;
    }
}

static void log_interfaces(const usb_config_desc_t *config_desc)
{
    if (!config_desc) {
        return;
    }
    int offset = 9; /* config header */
    while (offset + 9 <= config_desc->wTotalLength &&
           offset + 9 <= (int)sizeof(config_desc->val)) {
        uint8_t len = config_desc->val[offset];
        uint8_t type = config_desc->val[offset + 1];
        if (len == 0 || offset + len > config_desc->wTotalLength) {
            break;
        }
        if (type == 0x04) { /* interface descriptor */
            uint8_t num = config_desc->val[offset + 2];
            uint8_t alt = config_desc->val[offset + 3];
            uint8_t eps = config_desc->val[offset + 4];
            uint8_t cls = config_desc->val[offset + 5];
            uint8_t sub = config_desc->val[offset + 6];
            ESP_LOGI(TAG, "  interface %d alt %d class 0x%02X sub 0x%02X "
                     "endpoints %d", num, alt, cls, sub, eps);
            if (cls == 0x01) {
                ESP_LOGI(TAG, "  -> UAC candidate: class 0x01 sub 0x%02X",
                         sub);
            }
        }
        offset += len;
    }
    ESP_LOGI(TAG, "  config: %d interfaces, total %d bytes",
             config_desc->bNumInterfaces, config_desc->wTotalLength);
}

static void enumerate_device(uint8_t dev_addr)
{
    usb_device_handle_t dev_hdl = NULL;
    esp_err_t ret = usb_host_device_open(client_handle, dev_addr, &dev_hdl);
    if (ret != ESP_OK || !dev_hdl) {
        ESP_LOGW(TAG, "Open device addr %d failed: %d", dev_addr,
                 (int)ret);
        return;
    }
    ESP_LOGI(TAG, "Opened device addr %d", dev_addr);

    const usb_device_desc_t *dev_desc = NULL;
    if (usb_host_get_device_descriptor(dev_hdl, &dev_desc) == ESP_OK &&
        dev_desc) {
        ESP_LOGI(TAG, "  VID 0x%04X PID 0x%04X bcdUSB 0x%04X "
                 "device class 0x%02X, %d config(s)",
                 dev_desc->idVendor, dev_desc->idProduct,
                 dev_desc->bcdUSB, dev_desc->bDeviceClass,
                 dev_desc->bNumConfigurations);
    }

    usb_device_info_t info;
    if (usb_host_device_info(dev_hdl, &info) == ESP_OK) {
        ESP_LOGI(TAG, "  speed %d, bConfigurationValue %d",
                 info.speed, info.bConfigurationValue);
    }

    const usb_config_desc_t *config_desc = NULL;
    if (usb_host_get_active_config_descriptor(dev_hdl, &config_desc) ==
        ESP_OK && config_desc) {
        log_interfaces(config_desc);
    } else {
        ESP_LOGW(TAG, "  No active config descriptor");
    }

    ESP_LOGI(TAG, "  Enumeration only: no audio endpoint claimed, "
             "no playback/capture/feedback transfer implemented");
    ESP_ERROR_CHECK(usb_host_device_close(client_handle, dev_hdl));
}

static void client_task(void *arg)
{
    (void)arg;
    usb_host_client_config_t client_config = {
        .is_synchronous = false,
        .max_num_event_msg = CLIENT_EVENT_MSG,
        .async = {
            .client_event_callback = client_event_cb,
            .callback_arg = NULL,
        },
    };
    ESP_ERROR_CHECK(usb_host_client_register(&client_config,
                                            &client_handle));
    ESP_LOGI(TAG, "USB client registered");

    while (1) {
        bool work = false;
        for (int addr = 1; addr < MAX_DEV_ADDR; addr++) {
            if (pending_new[addr]) {
                pending_new[addr] = false;
                work = true;
                enumerate_device((uint8_t)addr);
            }
        }
        if (!work) {
            (void)usb_host_client_handle_events(client_handle,
                                               pdMS_TO_TICKS(100));
        }
    }
}

static void usb_lib_task(void *arg)
{
    (void)arg;
    usb_host_config_t host_config = {
        .skip_phy_setup = false,
        .intr_flags = ESP_INTR_FLAG_LEVEL1,
        .peripheral_map = BIT0,
    };
    ESP_ERROR_CHECK(usb_host_install(&host_config));
    ESP_LOGI(TAG, "USB Host installed, peripheral_map 0x%x",
             host_config.peripheral_map);
    while (1) {
        uint32_t event_flags = 0;
        (void)usb_host_lib_handle_events(portMAX_DELAY, &event_flags);
        if (event_flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) {
            (void)usb_host_device_free_all();
        }
        if (event_flags & USB_HOST_LIB_EVENT_FLAGS_ALL_FREE) {
            ESP_LOGI(TAG, "USB: all devices freed");
        }
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "UAC2 host enumeration framework (no audio driver)");
    assert(xTaskCreate(usb_lib_task, "usb_lib", 4096, NULL,
                       CONFIG_UAC2_HOST_PRIORITY, NULL) == pdTRUE);
    assert(xTaskCreate(client_task, "uac2_client", 5 * 1024, NULL,
                       CONFIG_UAC2_HOST_PRIORITY - 1, NULL) == pdTRUE);

    while (1) {
        usb_host_lib_info_t lib_info;
        if (usb_host_lib_info(&lib_info) == ESP_OK) {
            ESP_LOGI(TAG, "USB lib: %d device(s) attached",
                     lib_info.num_devices);
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_UAC2_ENUM_INTERVAL_MS));
    }
}

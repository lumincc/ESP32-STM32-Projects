#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "usb/usb_host.h"
#include "usb/usb_types_ch9.h"
#include "usb/usb_types_stack.h"

static const char *TAG = "ch348";

#define MAX_DEV_ADDR 128
#define CLIENT_EVENT_MSG 5
#define MAX_CHANNELS 8
#define RING_SIZE 256
#define TRANSFER_SIZE 64

typedef struct {
    uint8_t iface_num;
    uint8_t alt_setting;
    uint8_t in_ep;
    uint8_t out_ep;
    uint16_t in_mps;
    uint16_t out_mps;
    usb_transfer_t *in_transfer;
    usb_transfer_t *out_transfer;
    uint8_t ring[RING_SIZE];
    uint16_t head;
    uint16_t count;
    uint32_t rx_bytes;
    uint32_t echo_bytes;
    uint32_t overflow;
} ch348_channel_t;

static usb_host_client_handle_t client_handle;
static bool pending_new[MAX_DEV_ADDR];
static usb_device_handle_t dev_hdl;
static ch348_channel_t channels[MAX_CHANNELS];
static int num_channels;

static void ring_push(ch348_channel_t *ch, const uint8_t *data, int n)
{
    for (int i = 0; i < n; i++) {
        if (ch->count >= RING_SIZE) {
            ch->overflow++;
            continue;
        }
        ch->ring[ch->head] = data[i];
        ch->head = (uint16_t)((ch->head + 1) % RING_SIZE);
        ch->count++;
    }
}

static void in_cb(usb_transfer_t *transfer);

static void submit_in(ch348_channel_t *ch)
{
    usb_transfer_t *t = ch->in_transfer;
    t->device_handle = dev_hdl;
    t->bEndpointAddress = ch->in_ep;
    t->num_bytes = TRANSFER_SIZE;
    t->flags = 0;
    t->callback = in_cb;
    t->context = ch;
    if (usb_host_transfer_submit(t) != ESP_OK) {
        ESP_LOGW(TAG, "ch%d IN submit failed", ch->iface_num);
    }
}

static void in_cb(usb_transfer_t *transfer)
{
    ch348_channel_t *ch = (ch348_channel_t *)transfer->context;
    if (transfer->status == USB_TRANSFER_STATUS_COMPLETED &&
        transfer->actual_num_bytes > 0) {
        int n = transfer->actual_num_bytes;
        ring_push(ch, transfer->data_buffer, n);
        ch->rx_bytes += (uint32_t)n;
        ESP_LOGI(TAG, "ch%d rx %d bytes, ring %d/%d",
                 ch->iface_num, n, ch->count, RING_SIZE);
        usb_transfer_t *out = ch->out_transfer;
        memcpy(out->data_buffer, transfer->data_buffer, (size_t)n);
        out->device_handle = dev_hdl;
        out->bEndpointAddress = ch->out_ep;
        out->num_bytes = n;
        out->flags = 0;
        out->callback = NULL;
        out->context = ch;
        if (usb_host_transfer_submit(out) == ESP_OK) {
            ch->echo_bytes += (uint32_t)n;
        } else {
            ESP_LOGW(TAG, "ch%d echo submit failed", ch->iface_num);
        }
    } else if (transfer->status != USB_TRANSFER_STATUS_COMPLETED) {
        ESP_LOGW(TAG, "ch%d IN transfer status %d",
                 ch->iface_num, (int)transfer->status);
    }
    submit_in(ch);
}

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

typedef struct {
    uint8_t iface_num;
    uint8_t alt_setting;
    uint8_t cls;
    uint8_t sub;
    uint8_t in_ep;
    uint8_t out_ep;
    uint16_t in_mps;
    uint16_t out_mps;
} iface_candidate_t;

static int collect_candidates(const usb_config_desc_t *config_desc,
                             iface_candidate_t *cands, int max)
{
    int count = 0;
    int offset = 9; /* config header */
    while (offset < config_desc->wTotalLength) {
        uint8_t len = config_desc->val[offset];
        uint8_t type = config_desc->val[offset + 1];
        if (len == 0 || offset + len > config_desc->wTotalLength) {
            break;
        }
        if (type == 0x04 && count < max) {
            iface_candidate_t cand = {
                .iface_num = config_desc->val[offset + 2],
                .alt_setting = config_desc->val[offset + 3],
                .cls = config_desc->val[offset + 5],
                .sub = config_desc->val[offset + 6],
            };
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
                    if (attr == 2) { /* bulk */
                        if (addr & 0x80) {
                            cand.in_ep = addr;
                            cand.in_mps = mps & 0x07FF;
                        } else {
                            cand.out_ep = addr;
                            cand.out_mps = mps & 0x07FF;
                        }
                    }
                }
                p += elen;
            }
            if (cand.in_ep != 0 && cand.out_ep != 0 &&
                (cand.cls == 0x02 || cand.cls == 0x10)) {
                cands[count++] = cand;
                ESP_LOGI(TAG, "  candidate iface %d alt %d class 0x%02X "
                         "sub 0x%02X IN 0x%02X (mps %d) OUT 0x%02X (mps %d)",
                         cand.iface_num, cand.alt_setting, cand.cls,
                         cand.sub, cand.in_ep, cand.in_mps, cand.out_ep,
                         cand.out_mps);
            }
        }
        offset += len;
    }
    return count;
}

static void open_device(uint8_t dev_addr)
{
    if (dev_hdl) {
        ESP_LOGW(TAG, "Previous device still open; skipping addr %d",
                 dev_addr);
        return;
    }
    esp_err_t ret = usb_host_device_open(client_handle, dev_addr, &dev_hdl);
    if (ret != ESP_OK || !dev_hdl) {
        ESP_LOGW(TAG, "Open device addr %d failed: %d", dev_addr,
                 (int)ret);
        return;
    }
    const usb_device_desc_t *dev_desc = NULL;
    if (usb_host_get_device_descriptor(dev_hdl, &dev_desc) == ESP_OK &&
        dev_desc) {
        ESP_LOGI(TAG, "Device addr %d: VID 0x%04X PID 0x%04X bcdUSB "
                 "0x%04X class 0x%02X, %d config(s)",
                 dev_addr, dev_desc->idVendor, dev_desc->idProduct,
                 dev_desc->bcdUSB, dev_desc->bDeviceClass,
                 dev_desc->bNumConfigurations);
    }
    const usb_config_desc_t *config_desc = NULL;
    if (usb_host_get_config_desc(client_handle, dev_hdl, 1,
                                 &config_desc) != ESP_OK || !config_desc) {
        ESP_LOGW(TAG, "Config descriptor fetch failed for addr %d",
                 dev_addr);
        usb_host_device_close(client_handle, dev_hdl);
        dev_hdl = NULL;
        return;
    }
    iface_candidate_t cands[MAX_CHANNELS];
    int n = collect_candidates(config_desc, cands, MAX_CHANNELS);
    usb_host_free_config_desc(config_desc);
    if (n == 0) {
        ESP_LOGI(TAG, "No CDC data interfaces found; closing device");
        usb_host_device_close(client_handle, dev_hdl);
        dev_hdl = NULL;
        return;
    }
    num_channels = 0;
    for (int i = 0; i < n; i++) {
        ch348_channel_t *ch = &channels[num_channels];
        memset(ch, 0, sizeof(*ch));
        ch->iface_num = cands[i].iface_num;
        ch->alt_setting = cands[i].alt_setting;
        ch->in_ep = cands[i].in_ep;
        ch->out_ep = cands[i].out_ep;
        ch->in_mps = cands[i].in_mps;
        ch->out_mps = cands[i].out_mps;
        if (usb_host_interface_claim(client_handle, dev_hdl,
                                     cands[i].iface_num,
                                     cands[i].alt_setting) != ESP_OK) {
            ESP_LOGW(TAG, "Claim iface %d failed", cands[i].iface_num);
            continue;
        }
        if (usb_host_transfer_alloc(TRANSFER_SIZE, 0,
                                    &ch->in_transfer) != ESP_OK ||
            usb_host_transfer_alloc(TRANSFER_SIZE, 0,
                                    &ch->out_transfer) != ESP_OK) {
            ESP_LOGW(TAG, "Transfer alloc failed for iface %d",
                     cands[i].iface_num);
            usb_host_interface_release(client_handle, dev_hdl,
                                       cands[i].iface_num);
            continue;
        }
        ch->in_transfer->callback = in_cb;
        ch->in_transfer->context = ch;
        num_channels++;
        ESP_LOGI(TAG, "ch%d claimed iface %d (IN 0x%02X, OUT 0x%02X)",
                 num_channels - 1, cands[i].iface_num, cands[i].in_ep,
                 cands[i].out_ep);
        submit_in(ch);
    }
    ESP_LOGI(TAG, "%d CH348 UART channel(s) active", num_channels);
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
                open_device((uint8_t)addr);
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

static void local_uart_task(void *arg)
{
    int port = *(int *)arg;
    int tx, rx, baud;
    if (port == 1) {
        tx = CONFIG_CH348_LOCAL_UART1_TX_GPIO;
        rx = CONFIG_CH348_LOCAL_UART1_RX_GPIO;
        baud = CONFIG_CH348_LOCAL_UART1_BAUD;
    } else {
        tx = CONFIG_CH348_LOCAL_UART2_TX_GPIO;
        rx = CONFIG_CH348_LOCAL_UART2_RX_GPIO;
        baud = CONFIG_CH348_LOCAL_UART2_BAUD;
    }
    uart_config_t config = {
        .baud_rate = baud,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_LOGI(TAG, "Local UART%d: TX GPIO %d, RX GPIO %d, %d baud",
             port, tx, rx, baud);
    ESP_ERROR_CHECK(uart_driver_install(port, 2048, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(port, &config));
    ESP_ERROR_CHECK(uart_set_pin(port, tx, rx, UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));
    uint8_t buf[64];
    while (1) {
        int len = uart_read_bytes(port, buf, sizeof(buf) - 1,
                                  20 / portTICK_PERIOD_MS);
        if (len > 0) {
            ESP_LOGI(TAG, "Local UART%d rx %d bytes", port, len);
            ESP_ERROR_CHECK(uart_write_bytes(port, buf, len));
        }
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "CH348 multi-UART: 2 local UART + up to 8 USB UART");
    assert(xTaskCreate(usb_lib_task, "usb_lib", 4096, NULL,
                       CONFIG_CH348_HOST_PRIORITY, NULL) == pdTRUE);
    assert(xTaskCreate(client_task, "ch348_client", 5 * 1024, NULL,
                       CONFIG_CH348_HOST_PRIORITY - 1, NULL) == pdTRUE);
    static int uart1_port = 1;
    static int uart2_port = 2;
    assert(xTaskCreate(local_uart_task, "local_uart1", 3072, &uart1_port,
                       5, NULL) == pdTRUE);
    assert(xTaskCreate(local_uart_task, "local_uart2", 3072, &uart2_port,
                       5, NULL) == pdTRUE);
    while (1) {
        usb_host_lib_info_t lib_info;
        if (usb_host_lib_info(&lib_info) == ESP_OK) {
            ESP_LOGI(TAG, "USB lib: %d device(s) attached, %d channel(s)",
                     lib_info.num_devices, num_channels);
        }
        for (int i = 0; i < num_channels; i++) {
            ESP_LOGI(TAG, "ch%d: rx %u echo %u overflow %u ring %d/%d",
                     i, channels[i].rx_bytes, channels[i].echo_bytes,
                     channels[i].overflow, channels[i].count, RING_SIZE);
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_CH348_ENUM_INTERVAL_MS));
    }
}

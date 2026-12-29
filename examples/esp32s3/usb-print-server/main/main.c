#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "usb/usb_host.h"

#define TAG "usb-print-server"

#define USB_CLASS_PRINTER 0x07

typedef enum {
    ST_IDLE,
    ST_READY,
} printer_state_t;

static usb_host_client_handle_t client_hdl;
static usb_device_handle_t dev_hdl;
static printer_state_t state = ST_IDLE;
static uint8_t printer_iface;
static uint8_t ep_out;
static uint8_t ep_in;
static uint16_t ep_out_mps;
static usb_transfer_t *out_transfer;
static usb_transfer_t *in_transfer;
static bool job_active;

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)data;
    static EventGroupHandle_t *events;
    static int retry;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (retry < CONFIG_PRINT_SERVER_WIFI_MAX_RETRY) {
            esp_wifi_connect();
            retry++;
        } else {
            xEventGroupSetBits(*events, BIT1);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        retry = 0;
        xEventGroupSetBits(*events, BIT0);
    }
}

static bool wifi_init(EventGroupHandle_t *events_out)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    EventGroupHandle_t events = xEventGroupCreate();
    /* stash the handle for the handler via a static */
    static EventGroupHandle_t saved;
    saved = events;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        wifi_event_handler, &saved, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        wifi_event_handler, &saved, NULL));
    wifi_config_t wifi_cfg = {0};
    strlcpy((char *)wifi_cfg.sta.ssid, CONFIG_PRINT_SERVER_WIFI_SSID,
            sizeof(wifi_cfg.sta.ssid));
    strlcpy((char *)wifi_cfg.sta.password, CONFIG_PRINT_SERVER_WIFI_PASSWORD,
            sizeof(wifi_cfg.sta.password));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    EventBits_t bits = xEventGroupWaitBits(events, BIT0 | BIT1, pdTRUE, pdFALSE,
                                           pdMS_TO_TICKS(20000));
    *events_out = events;
    return (bits & BIT0) != 0;
}

static void printer_reset(void)
{
    if (dev_hdl && state == ST_READY) {
        usb_host_interface_release(client_hdl, dev_hdl, printer_iface);
    }
    if (out_transfer) {
        usb_host_transfer_free(out_transfer);
        out_transfer = NULL;
    }
    if (in_transfer) {
        usb_host_transfer_free(in_transfer);
        in_transfer = NULL;
    }
    if (dev_hdl) {
        usb_host_device_close(client_hdl, dev_hdl);
        dev_hdl = NULL;
    }
    state = ST_IDLE;
    job_active = false;
}

static bool find_printer_interface(const usb_config_desc_t *config_desc)
{
    int offset = 9; /* config header */
    while (offset < config_desc->wTotalLength) {
        uint8_t len = config_desc->val[offset];
        uint8_t type = config_desc->val[offset + 1];
        if (len == 0 || offset + len > config_desc->wTotalLength) {
            break;
        }
        if (type == 0x04 && len >= 9 && config_desc->val[offset + 5] == USB_CLASS_PRINTER) {
            uint8_t iface_num = config_desc->val[offset + 2];
            int p = offset + len;
            uint8_t found_out = 0;
            uint8_t found_in = 0;
            uint16_t found_mps = 0;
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
                    if ((attr & 0x03) == 0x02) { /* bulk */
                        if (addr & 0x80) {
                            found_in = addr;
                        } else {
                            found_out = addr;
                            found_mps = mps & 0x07FF;
                        }
                    }
                }
                p += elen;
            }
            if (found_out != 0) {
                printer_iface = iface_num;
                ep_out = found_out;
                ep_in = found_in;
                ep_out_mps = found_mps;
                return true;
            }
        }
        offset += len;
    }
    return false;
}

static SemaphoreHandle_t out_sem;
static SemaphoreHandle_t in_sem;

static void out_cb(usb_transfer_t *transfer)
{
    (void)transfer;
    xSemaphoreGive(out_sem);
}

#if CONFIG_PRINT_SERVER_STATUS_READ
static void in_cb(usb_transfer_t *transfer)
{
    if (transfer->status == USB_TRANSFER_STATUS_COMPLETED && transfer->actual_num_bytes > 0) {
        ESP_LOGI(TAG, "printer status: %d bytes", transfer->actual_num_bytes);
        ESP_LOG_BUFFER_HEX(TAG, transfer->data_buffer, transfer->actual_num_bytes);
    }
    xSemaphoreGive(in_sem);
}
#endif

static void client_event_cb(const usb_host_client_event_msg_t *event_msg, void *arg)
{
    (void)arg;
    if (event_msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
        if (state != ST_IDLE) {
            ESP_LOGW(TAG, "device %d attached while busy, ignoring", event_msg->new_dev.address);
            return;
        }
        esp_err_t err = usb_host_device_open(client_hdl, event_msg->new_dev.address, &dev_hdl);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "device open failed: %s", esp_err_to_name(err));
            return;
        }
        const usb_config_desc_t *config_desc = NULL;
        err = usb_host_get_config_desc(client_hdl, dev_hdl, 1, &config_desc);
        if (err != ESP_OK || !config_desc) {
            ESP_LOGE(TAG, "config descriptor fetch failed: %s", esp_err_to_name(err));
            printer_reset();
            return;
        }
        bool found = find_printer_interface(config_desc);
        usb_host_free_config_desc(config_desc);
        if (!found) {
            ESP_LOGW(TAG, "no Printer class interface with bulk OUT found");
            printer_reset();
            return;
        }
        err = usb_host_interface_claim(client_hdl, dev_hdl, printer_iface, 0);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "interface claim failed: %s", esp_err_to_name(err));
            printer_reset();
            return;
        }
        err = usb_host_transfer_alloc((size_t)CONFIG_PRINT_SERVER_JOB_CHUNK, 0, &out_transfer);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "OUT transfer alloc failed: %s", esp_err_to_name(err));
            printer_reset();
            return;
        }
        out_transfer->device_handle = dev_hdl;
        out_transfer->bEndpointAddress = ep_out;
        out_transfer->callback = out_cb;
        state = ST_READY;
        ESP_LOGI(TAG, "printer ready: iface %d OUT 0x%02X mps %d IN 0x%02X",
                 printer_iface, ep_out, ep_out_mps, ep_in);
    } else if (event_msg->event == USB_HOST_CLIENT_EVENT_DEV_GONE) {
        if (dev_hdl && event_msg->dev_gone.dev_hdl == dev_hdl) {
            ESP_LOGI(TAG, "printer device gone");
            printer_reset();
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

static bool submit_out(uint8_t *data, int len)
{
    out_transfer->num_bytes = len;
    memcpy(out_transfer->data_buffer, data, (size_t)len);
    if (usb_host_transfer_submit(out_transfer) != ESP_OK) {
        return false;
    }
    if (xSemaphoreTake(out_sem, pdMS_TO_TICKS(5000)) != pdTRUE) {
        ESP_LOGE(TAG, "bulk OUT timeout");
        return false;
    }
    return out_transfer->status == USB_TRANSFER_STATUS_COMPLETED;
}

#if CONFIG_PRINT_SERVER_STATUS_READ
static void read_status_once(void)
{
    if (ep_in == 0) {
        return;
    }
    if (!in_transfer) {
        if (usb_host_transfer_alloc(64, 0, &in_transfer) != ESP_OK) {
            return;
        }
        in_transfer->device_handle = dev_hdl;
        in_transfer->bEndpointAddress = ep_in;
        in_transfer->callback = in_cb;
    }
    in_transfer->num_bytes = 64;
    if (usb_host_transfer_submit(in_transfer) == ESP_OK) {
        xSemaphoreTake(in_sem, pdMS_TO_TICKS(2000));
    }
}
#endif

static void server_task(void *arg)
{
    (void)arg;
    int listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listen_sock < 0) {
        ESP_LOGE(TAG, "socket create failed");
        vTaskDelete(NULL);
        return;
    }
    int one = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(CONFIG_PRINT_SERVER_PORT),
        .sin_addr = { .s_addr = htonl(INADDR_ANY) },
    };
    if (bind(listen_sock, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(listen_sock, 1) != 0) {
        ESP_LOGE(TAG, "bind/listen failed");
        close(listen_sock);
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "RAW server listening on port %d", CONFIG_PRINT_SERVER_PORT);
    while (1) {
        struct sockaddr_in peer = {0};
        socklen_t peer_len = sizeof(peer);
        int conn = accept(listen_sock, (struct sockaddr *)&peer, &peer_len);
        if (conn < 0) {
            continue;
        }
        ESP_LOGI(TAG, "job from %s", inet_ntoa(peer.sin_addr));
        if (state != ST_READY) {
            ESP_LOGW(TAG, "no printer attached; dropping job");
            close(conn);
            continue;
        }
        job_active = true;
        uint8_t *chunk = malloc((size_t)CONFIG_PRINT_SERVER_JOB_CHUNK);
        if (!chunk) {
            close(conn);
            job_active = false;
            continue;
        }
        uint32_t total = 0;
        while (1) {
            ssize_t n = recv(conn, chunk, CONFIG_PRINT_SERVER_JOB_CHUNK, 0);
            if (n <= 0) {
                break;
            }
            if (!submit_out(chunk, (int)n)) {
                ESP_LOGE(TAG, "bulk OUT failed at %u bytes", total);
                break;
            }
            total += (uint32_t)n;
        }
        free(chunk);
        close(conn);
        job_active = false;
        ESP_LOGI(TAG, "job complete: %u bytes", total);
#if CONFIG_PRINT_SERVER_STATUS_READ
        read_status_once();
#endif
    }
}

void app_main(void)
{
    out_sem = xSemaphoreCreateBinary();
    in_sem = xSemaphoreCreateBinary();

    EventGroupHandle_t wifi_events;
    bool connected = wifi_init(&wifi_events);
    if (!connected) {
        ESP_LOGW(TAG, "continuing without Wi-Fi; RAW server will not be reachable");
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
    xTaskCreate(usb_lib_task, "usb_lib", 4096, NULL, CONFIG_PRINT_SERVER_HOST_PRIORITY, NULL);
    xTaskCreate(client_task, "usb_client", 4096, NULL, CONFIG_PRINT_SERVER_HOST_PRIORITY - 1, NULL);
    xTaskCreate(server_task, "raw_server", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "usb-print-server ready");
}

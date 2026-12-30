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
#define CLOCK_MAX_INPUTS 8
#define AS_MAX 16
#define TERMINAL_MAX 32

typedef enum {
    ST_IDLE,
    ST_RUNNING,
} stream_state_t;

typedef enum {
    CLOCK_KIND_SOURCE,
    CLOCK_KIND_SELECTOR,
    CLOCK_KIND_VALID_SOURCE,
} clock_kind_t;

typedef struct {
    uint8_t id;
    clock_kind_t kind;
    uint8_t nr_inputs;
    uint8_t inputs[CLOCK_MAX_INPUTS];
} clock_unit_t;

typedef struct {
    uint8_t num;
    uint8_t alt;
    uint8_t terminal_link;
    uint32_t rate;
    bool has_rate;
} as_interface_t;

typedef struct {
    bool has_as;
    uint8_t iface_num;
    uint8_t alt;
    uint32_t rate;
} uac2_parse_result_t;

static usb_host_client_handle_t client_handle;
static bool pending_new[MAX_DEV_ADDR];
static stream_state_t stream_state = ST_IDLE;
static bool pending_dev_gone;

static uint16_t rd_le16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void log_id_list(const char *label, const uint8_t *ids, int count)
{
    for (int i = 0; i < count; i++) {
        ESP_LOGI(TAG, "    %s[%d] = %d", label, i, ids[i]);
    }
}

static const char *clock_kind_name(clock_kind_t kind)
{
    switch (kind) {
    case CLOCK_KIND_SOURCE:
        return "Clock Source";
    case CLOCK_KIND_SELECTOR:
        return "Clock Selector";
    case CLOCK_KIND_VALID_SOURCE:
        return "Clock Valid Source";
    }
    return "Clock";
}

static void add_clock_unit(clock_unit_t *table, int *count, uint8_t id,
                           clock_kind_t kind, const uint8_t *desc,
                           int input_offset, int nr_inputs)
{
    if (*count >= CONFIG_UAC2_HOST_CLOCK_TABLE_SIZE) {
        ESP_LOGW(TAG, "Clock table full, dropping unit %d", id);
        return;
    }
    clock_unit_t *unit = &table[*count];
    unit->id = id;
    unit->kind = kind;
    if (nr_inputs > CLOCK_MAX_INPUTS) {
        ESP_LOGW(TAG, "Clock unit %d: truncating %d inputs to %d", id,
                 nr_inputs, CLOCK_MAX_INPUTS);
        nr_inputs = CLOCK_MAX_INPUTS;
    }
    unit->nr_inputs = (uint8_t)nr_inputs;
    for (int i = 0; i < nr_inputs; i++) {
        unit->inputs[i] = desc[input_offset + i];
    }
    (*count)++;
}

static void add_terminal_id(uint8_t *list, int *count, uint8_t id)
{
    for (int i = 0; i < *count; i++) {
        if (list[i] == id) {
            return;
        }
    }
    if (*count >= TERMINAL_MAX) {
        ESP_LOGW(TAG, "Terminal list full, dropping id %d", id);
        return;
    }
    list[(*count)++] = id;
}

static int record_as_interface(as_interface_t *list, int *count, uint8_t num,
                               uint8_t alt)
{
    for (int i = 0; i < *count; i++) {
        if (list[i].num == num && list[i].alt == alt) {
            return i;
        }
    }
    if (*count >= AS_MAX) {
        ESP_LOGW(TAG, "AS interface list full, dropping interface %d alt %d",
                 num, alt);
        return -1;
    }
    list[*count] = (as_interface_t){
        .num = num,
        .alt = alt,
        .terminal_link = 0,
        .rate = 0,
        .has_rate = false,
    };
    return (*count)++;
}

static void stream_start(uint8_t iface, uint8_t alt, uint32_t rate)
{
    if (stream_state == ST_RUNNING) {
        return;
    }
    stream_state = ST_RUNNING;
    ESP_LOGI(TAG, "stream state: START (interface %d alt %d, rate %u Hz)",
             iface, alt, (unsigned)rate);
}

static void stream_stop(void)
{
    if (stream_state == ST_IDLE) {
        return;
    }
    stream_state = ST_IDLE;
    ESP_LOGI(TAG, "stream state: STOP");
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
        pending_dev_gone = true;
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
    int offset = 9;
    while (offset + 9 <= config_desc->wTotalLength) {
        uint8_t len = config_desc->val[offset];
        uint8_t type = config_desc->val[offset + 1];
        if (len == 0 || offset + len > config_desc->wTotalLength) {
            break;
        }
        if (type == 0x04) {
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

static uac2_parse_result_t parse_uac2_descriptors(
    const usb_config_desc_t *config_desc)
{
    uac2_parse_result_t result = {0};
    if (!config_desc) {
        return result;
    }
    int limit = config_desc->wTotalLength;

    clock_unit_t clock_table[CONFIG_UAC2_HOST_CLOCK_TABLE_SIZE];
    int clock_count = 0;
    as_interface_t as_list[AS_MAX];
    int as_count = 0;
    uint8_t terminal_ids[TERMINAL_MAX];
    int terminal_count = 0;

    uint8_t cur_num = 0;
    uint8_t cur_alt = 0;
    uint8_t cur_cls = 0;
    uint8_t cur_sub = 0;
    bool cur_is_as = false;
    int cur_as_index = -1;

    int offset = 9;
    while (offset + 2 <= limit) {
        uint8_t len = config_desc->val[offset];
        uint8_t type = config_desc->val[offset + 1];
        if (len < 2 || offset + len > limit) {
            break;
        }
        const uint8_t *d = &config_desc->val[offset];
        switch (type) {
        case 0x04:
            if (len >= 7) {
                cur_num = d[2];
                cur_alt = d[3];
                cur_cls = d[5];
                cur_sub = d[6];
                cur_is_as = (cur_cls == 0x01 && cur_sub == 0x01);
                cur_as_index = -1;
                if (cur_cls == 0x01) {
                    if (cur_sub == 0x00) {
                        ESP_LOGI(TAG, "  audio interface %d alt %d: "
                                 "Audio Control", cur_num, cur_alt);
                    } else if (cur_sub == 0x01) {
                        ESP_LOGI(TAG, "  audio interface %d alt %d: "
                                 "Audio Streaming", cur_num, cur_alt);
                        cur_as_index = record_as_interface(
                            as_list, &as_count, cur_num, cur_alt);
                    } else if (cur_sub == 0x02) {
                        ESP_LOGI(TAG, "  audio interface %d alt %d: "
                                 "MIDI Streaming", cur_num, cur_alt);
                    } else {
                        ESP_LOGI(TAG, "  audio interface %d alt %d: "
                                 "unknown subclass 0x%02X", cur_num,
                                 cur_alt, cur_sub);
                    }
                }
            }
            break;
        case 0x24:
            if (len >= 3) {
                switch (d[2]) {
                case 0x01:
                    if (len >= 7) {
                        ESP_LOGI(TAG, "  AC header: bcdADC 0x%04X, "
                                 "wTotalLength %u", rd_le16(d + 3),
                                 (unsigned)rd_le16(d + 5));
                    }
                    break;
                case 0x02:
                    if (len >= 5) {
                        ESP_LOGI(TAG, "  AC Input Terminal %d: "
                                 "wTerminalType 0x%04X", d[2],
                                 rd_le16(d + 3));
                        add_terminal_id(terminal_ids, &terminal_count,
                                        d[2]);
                    }
                    break;
                case 0x03:
                    if (len >= 5) {
                        ESP_LOGI(TAG, "  AC Output Terminal %d: "
                                 "wTerminalType 0x%04X", d[2],
                                 rd_le16(d + 3));
                        add_terminal_id(terminal_ids, &terminal_count,
                                        d[2]);
                    }
                    break;
                case 0x04:
                    if (len >= 3) {
                        int count = len - 3;
                        ESP_LOGI(TAG, "  AC Mixer Unit %d: %d input(s)",
                                 d[2], count);
                        if (count > 0) {
                            log_id_list("input", d + 3, count);
                        }
                    }
                    break;
                case 0x05:
                    if (len >= 3) {
                        int count = len - 3;
                        ESP_LOGI(TAG, "  AC Selector Unit %d: %d input(s)",
                                 d[2], count);
                        if (count > 0) {
                            log_id_list("input", d + 3, count);
                        }
                    }
                    break;
                case 0x06:
                    if (len >= 4) {
                        ESP_LOGI(TAG, "  AC Feature Unit %d: input %d",
                                 d[2], d[3]);
                    }
                    break;
                case 0x07:
                    if (len >= 4) {
                        int count = d[3];
                        if (count > len - 4) {
                            count = len - 4;
                        }
                        ESP_LOGI(TAG, "  AC Processing Unit %d: %d input(s)",
                                 d[2], count);
                        if (count > 0) {
                            log_id_list("input", d + 4, count);
                        }
                    }
                    break;
                case 0x08:
                    ESP_LOGI(TAG, "  AC Extension Unit %d", d[2]);
                    break;
                case 0x0A:
                    if (len >= 4) {
                        int count = d[3];
                        if (count > len - 4) {
                            count = len - 4;
                        }
                        ESP_LOGI(TAG, "  AC Clock Selector Unit %d: "
                                 "%d input(s)", d[2], count);
                        if (count > 0) {
                            log_id_list("input", d + 4, count);
                        }
                        add_clock_unit(clock_table, &clock_count, d[2],
                                       CLOCK_KIND_SELECTOR, d, 4, count);
                    }
                    break;
                case 0x0B:
                    if (len >= 4) {
                        ESP_LOGI(TAG, "  AC Clock Source Unit %d: "
                                 "bmClockType 0x%02X", d[2], d[3]);
                        add_clock_unit(clock_table, &clock_count, d[2],
                                       CLOCK_KIND_SOURCE, d, 0, 0);
                    }
                    break;
                case 0x0C:
                    if (len >= 4) {
                        int count = d[3];
                        if (count > len - 4) {
                            count = len - 4;
                        }
                        ESP_LOGI(TAG, "  AC Clock Valid Source %d: "
                                 "%d input(s)", d[2], count);
                        if (count > 0) {
                            log_id_list("input", d + 4, count);
                        }
                        add_clock_unit(clock_table, &clock_count, d[2],
                                       CLOCK_KIND_VALID_SOURCE, d, 4, count);
                    }
                    break;
                default:
                    ESP_LOGI(TAG, "  AC class-specific subtype 0x%02X "
                             "(len %d)", d[2], len);
                    break;
                }
            }
            break;
        case 0x25:
            if (len >= 3) {
                switch (d[2]) {
                case 0x01:
                    if (len >= 6) {
                        if (cur_is_as && cur_as_index < 0) {
                            cur_as_index = record_as_interface(
                                as_list, &as_count, cur_num, cur_alt);
                        }
                        if (cur_is_as && cur_as_index >= 0) {
                            as_list[cur_as_index].terminal_link = d[2];
                        }
                        ESP_LOGI(TAG, "  AS interface header: interface %d "
                                 "alt %d, bTerminalLink %d, bDelay %d, "
                                 "wFormatTag 0x%04X", cur_num, cur_alt,
                                 d[2], d[3], rd_le16(d + 4));
                    }
                    break;
                case 0x02:
                    ESP_LOGI(TAG, "  AS Input Terminal subtype (not used)");
                    break;
                case 0x03:
                    ESP_LOGI(TAG, "  AS Output Terminal subtype");
                    break;
                case 0x06:
                    if (len >= 8) {
                        uint32_t rate = 0;
                        bool has_rate = false;
                        if (len >= 12) {
                            rate = rd_le32(d + 8);
                            has_rate = true;
                        }
                        ESP_LOGI(TAG, "  AS Type I Format: bFormatType %d, "
                                 "bNrChannels %d, bSubslotSize %d, "
                                 "bmBitsPerSample 0x%02X, wFormatTag 0x%04X",
                                 d[2], d[3], d[4], d[5], rd_le16(d + 6));
                        if (has_rate) {
                            ESP_LOGI(TAG, "  AS preferred rate: %u Hz",
                                     (unsigned)rate);
                            if (cur_is_as && cur_as_index >= 0) {
                                as_list[cur_as_index].rate = rate;
                                as_list[cur_as_index].has_rate = true;
                            }
                        }
                    }
                    break;
                case 0x07:
                    if (len >= 8) {
                        uint32_t rate = 0;
                        bool has_rate = false;
                        if (len >= 12) {
                            rate = rd_le32(d + 8);
                            has_rate = true;
                        }
                        ESP_LOGI(TAG, "  AS Type II Format: bFormatType %d, "
                                 "bNrChannels %d, bSubslotSize %d, "
                                 "bmBitsPerSample 0x%02X, wFormatTag 0x%04X, "
                                 "sample-rate table follows", d[2], d[3],
                                 d[4], d[5], rd_le16(d + 6));
                        if (has_rate) {
                            ESP_LOGI(TAG, "  AS preferred rate: %u Hz",
                                     (unsigned)rate);
                            if (cur_is_as && cur_as_index >= 0) {
                                as_list[cur_as_index].rate = rate;
                                as_list[cur_as_index].has_rate = true;
                            }
                        }
                    }
                    break;
                case 0x08:
                    if (len >= 3) {
                        int count = (len - 3) / 4;
                        uint32_t rate = 0;
                        bool has_rate = false;
                        if (count > 0) {
                            rate = rd_le32(d + 3);
                            has_rate = true;
                        }
                        ESP_LOGI(TAG, "  AS Type III Format: bFormatType %d, "
                                 "%d sample rate(s)", d[2], count);
                        if (has_rate) {
                            ESP_LOGI(TAG, "  AS preferred rate: %u Hz",
                                     (unsigned)rate);
                            if (cur_is_as && cur_as_index >= 0) {
                                as_list[cur_as_index].rate = rate;
                                as_list[cur_as_index].has_rate = true;
                            }
                        }
                    }
                    break;
                default:
                    ESP_LOGI(TAG, "  AS class-specific subtype 0x%02X "
                             "(len %d)", d[2], len);
                    break;
                }
            }
            break;
        case 0x05:
            if (len >= 7 && cur_is_as) {
                const char *transfer = (d[3] & 0x03) == 1
                                           ? "isochronous"
                                           : "non-isochronous";
                ESP_LOGI(TAG, "  AS endpoint 0x%02X: bmAttributes 0x%02X "
                         "(%s), wMaxPacketSize %d, bInterval %d", d[2],
                         d[3], transfer, rd_le16(d + 4), d[6]);
            }
            break;
        default:
            break;
        }
        offset += len;
    }

    if (as_count > 0) {
        result.has_as = true;
        result.iface_num = as_list[0].num;
        result.alt = as_list[0].alt;
        result.rate = as_list[0].has_rate ? as_list[0].rate : 0;
    }

    ESP_LOGI(TAG, "  clock topology: %d clock unit(s)", clock_count);
    for (int i = 0; i < clock_count; i++) {
        ESP_LOGI(TAG, "    %s %d: %d input(s)", clock_kind_name(clock_table[i].kind),
                 clock_table[i].id, clock_table[i].nr_inputs);
        if (clock_table[i].nr_inputs > 0) {
            log_id_list("input", clock_table[i].inputs,
                        clock_table[i].nr_inputs);
        }
    }

    for (int i = 0; i < as_count; i++) {
        bool is_terminal = false;
        bool is_clock = false;
        for (int j = 0; j < terminal_count; j++) {
            if (terminal_ids[j] == as_list[i].terminal_link) {
                is_terminal = true;
            }
        }
        for (int j = 0; j < clock_count; j++) {
            if (clock_table[j].id == as_list[i].terminal_link) {
                is_clock = true;
            }
        }
        const char *target = is_terminal ? "terminal" :
                             is_clock    ? "clock unit"
                                         : "unresolved id";
        ESP_LOGI(TAG, "  AS interface %d alt %d: bTerminalLink %d -> %s %d",
                 as_list[i].num, as_list[i].alt, as_list[i].terminal_link,
                 target, as_list[i].terminal_link);
    }

    return result;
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
        uac2_parse_result_t parsed = parse_uac2_descriptors(config_desc);
        if (parsed.has_as) {
            stream_start(parsed.iface_num, parsed.alt, parsed.rate);
        } else {
            stream_stop();
        }
    } else {
        ESP_LOGW(TAG, "  No active config descriptor");
    }

    ESP_LOGI(TAG, "  Descriptor parsing only: no isochronous streaming "
             "in ESP-IDF v5.5.6");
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
        if (pending_dev_gone) {
            pending_dev_gone = false;
            stream_stop();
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
    ESP_LOGI(TAG, "UAC2 host descriptor parsing (no isochronous streaming "
             "in ESP-IDF v5.5.6)");
    assert(xTaskCreate(usb_lib_task, "usb_lib", 4096, NULL,
                       CONFIG_UAC2_HOST_PRIORITY, NULL) == pdTRUE);
    assert(xTaskCreate(client_task, "uac2_client", 5 * 1024, NULL,
                       CONFIG_UAC2_HOST_PRIORITY - 1, NULL) == pdTRUE);

    while (1) {
        usb_host_lib_info_t lib_info;
        if (usb_host_lib_info(&lib_info) == ESP_OK) {
            ESP_LOGI(TAG, "USB lib: %d device(s) attached, stream state: %s",
                     lib_info.num_devices,
                     stream_state == ST_RUNNING ? "RUNNING" : "IDLE");
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_UAC2_ENUM_INTERVAL_MS));
    }
}

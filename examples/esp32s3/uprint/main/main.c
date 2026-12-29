#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dirent.h>
#include <dirent.h>

#include "driver/sdmmc_host.h"
#include "esp_console.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"
#include "usb/usb_host.h"

#define TAG "uprint"

#define CDC_MAX_TRANSFER 64

typedef enum {
    UPRINT_IDLE,
    UPRINT_RUNNING,
    UPRINT_PAUSED,
} print_state_t;

static usb_host_client_handle_t client_hdl;
static usb_device_handle_t dev_hdl;
static bool printer_attached;
static uint8_t printer_iface;
static uint8_t ep_out;
static uint8_t ep_in;
static usb_transfer_t *out_transfer;
static usb_transfer_t *in_transfer;
static SemaphoreHandle_t out_sem;
static SemaphoreHandle_t in_sem;
static volatile print_state_t print_state = UPRINT_IDLE;
static volatile bool cancel_requested;
static char current_file[64];
static uint32_t total_lines;
static uint32_t sent_lines;

static void printer_reset(void)
{
    if (dev_hdl && printer_attached) {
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
    printer_attached = false;
}

static bool find_cdc_data_interface(const usb_config_desc_t *config_desc)
{
    int offset = 9;
    while (offset < config_desc->wTotalLength) {
        uint8_t len = config_desc->val[offset];
        uint8_t type = config_desc->val[offset + 1];
        if (len == 0 || offset + len > config_desc->wTotalLength) {
            break;
        }
        if (type == 0x04 && len >= 9 &&
            (config_desc->val[offset + 5] == 0x02 ||
             config_desc->val[offset + 5] == 0x10)) {
            uint8_t iface_num = config_desc->val[offset + 2];
            int p = offset + len;
            uint8_t found_out = 0;
            uint8_t found_in = 0;
            while (p < config_desc->wTotalLength) {
                uint8_t elen = config_desc->val[p];
                uint8_t etype = config_desc->val[p + 1];
                if (elen == 0 || p + elen > config_desc->wTotalLength) {
                    break;
                }
                if (etype == 0x04) {
                    break;
                }
                if (etype == 0x05 && elen >= 7) {
                    uint8_t addr = config_desc->val[p + 2];
                    uint8_t attr = config_desc->val[p + 3];
                    if ((attr & 0x03) == 0x02) { /* bulk */
                        if (addr & 0x80) {
                            found_in = addr;
                        } else {
                            found_out = addr;
                        }
                    }
                }
                p += elen;
            }
            if (found_out != 0 && found_in != 0) {
                printer_iface = iface_num;
                ep_out = found_out;
                ep_in = found_in;
                return true;
            }
        }
        offset += len;
    }
    return false;
}

static void out_cb(usb_transfer_t *transfer)
{
    (void)transfer;
    xSemaphoreGive(out_sem);
}

static void in_cb(usb_transfer_t *transfer)
{
    (void)transfer;
    xSemaphoreGive(in_sem);
}

static void client_event_cb(const usb_host_client_event_msg_t *event_msg, void *arg)
{
    (void)arg;
    if (event_msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
        if (printer_attached) {
            return;
        }
        esp_err_t err = usb_host_device_open(client_hdl, event_msg->new_dev.address, &dev_hdl);
        if (err != ESP_OK) {
            return;
        }
        const usb_config_desc_t *config_desc = NULL;
        err = usb_host_get_config_desc(client_hdl, dev_hdl, 1, &config_desc);
        if (err != ESP_OK || !config_desc) {
            printer_reset();
            return;
        }
        bool found = find_cdc_data_interface(config_desc);
        usb_host_free_config_desc(config_desc);
        if (!found) {
            ESP_LOGW(TAG, "no CDC data interface found");
            printer_reset();
            return;
        }
        err = usb_host_interface_claim(client_hdl, dev_hdl, printer_iface, 0);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "interface claim failed: %s", esp_err_to_name(err));
            printer_reset();
            return;
        }
        err = usb_host_transfer_alloc(CDC_MAX_TRANSFER, 0, &out_transfer);
        if (err != ESP_OK) {
            printer_reset();
            return;
        }
        out_transfer->device_handle = dev_hdl;
        out_transfer->bEndpointAddress = ep_out;
        out_transfer->callback = out_cb;
        err = usb_host_transfer_alloc(CDC_MAX_TRANSFER, 0, &in_transfer);
        if (err != ESP_OK) {
            printer_reset();
            return;
        }
        in_transfer->device_handle = dev_hdl;
        in_transfer->bEndpointAddress = ep_in;
        in_transfer->callback = in_cb;
        printer_attached = true;
        ESP_LOGI(TAG, "printer attached: iface %d OUT 0x%02X IN 0x%02X",
                 printer_iface, ep_out, ep_in);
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

static bool send_line(const char *line)
{
    size_t len = strlen(line);
    if (len == 0 || len > CDC_MAX_TRANSFER - 2) {
        return false;
    }
    out_transfer->num_bytes = (int)len + 1;
    memcpy(out_transfer->data_buffer, line, len);
    out_transfer->data_buffer[len] = '\n';
    if (usb_host_transfer_submit(out_transfer) != ESP_OK) {
        return false;
    }
    if (xSemaphoreTake(out_sem, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return false;
    }
    return out_transfer->status == USB_TRANSFER_STATUS_COMPLETED;
}

static bool wait_ack(void)
{
    TickType_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(CONFIG_UPRINT_ACK_TIMEOUT_MS);
    while (1) {
        in_transfer->num_bytes = CDC_MAX_TRANSFER;
        if (usb_host_transfer_submit(in_transfer) != ESP_OK) {
            return false;
        }
        if (xSemaphoreTake(in_sem, pdMS_TO_TICKS(500)) != pdTRUE) {
            if (xTaskGetTickCount() > deadline) {
                return false;
            }
            continue;
        }
        if (in_transfer->status != USB_TRANSFER_STATUS_COMPLETED) {
            if (xTaskGetTickCount() > deadline) {
                return false;
            }
            continue;
        }
        char buf[CDC_MAX_TRANSFER + 1];
        size_t n = (size_t)in_transfer->actual_num_bytes;
        if (n > CDC_MAX_TRANSFER) {
            n = CDC_MAX_TRANSFER;
        }
        memcpy(buf, in_transfer->data_buffer, n);
        buf[n] = 0;
        if (strstr(buf, "ok") != NULL) {
            return true;
        }
        if (xTaskGetTickCount() > deadline) {
            return false;
        }
    }
}

static void print_task(void *arg)
{
    char *path = (char *)arg;
    FILE *f = fopen(path, "r");
    if (!f) {
        ESP_LOGE(TAG, "cannot open %s", path);
        vTaskDelete(NULL);
        return;
    }
    print_state = UPRINT_RUNNING;
    cancel_requested = false;
    strlcpy(current_file, path, sizeof(current_file));
    char line[128];
    uint32_t last_reported_pct = 0;
    while (fgets(line, sizeof(line), f)) {
        if (cancel_requested) {
            break;
        }
        while (print_state == UPRINT_PAUSED && !cancel_requested) {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        if (cancel_requested) {
            break;
        }
        char *nl = strchr(line, '\n');
        if (nl) {
            *nl = 0;
        }
        if (line[0] == ';' || line[0] == 0) {
            continue;
        }
        if (!send_line(line)) {
            ESP_LOGE(TAG, "send failed at line %lu", (unsigned long)(sent_lines + 1));
            break;
        }
        if (!wait_ack()) {
            ESP_LOGE(TAG, "ack timeout at line %lu", (unsigned long)(sent_lines + 1));
            break;
        }
        sent_lines++;
        if (total_lines > 0) {
            uint32_t pct = (sent_lines * 100) / total_lines;
            if (pct >= last_reported_pct + CONFIG_UPRINT_M73_INTERVAL) {
                char report[32];
                snprintf(report, sizeof(report), "M73 P%lu", (unsigned long)pct);
                send_line(report);
                last_reported_pct = pct;
            }
        }
    }
    fclose(f);
    print_state = UPRINT_IDLE;
    ESP_LOGI(TAG, "print %s: %lu/%lu lines", cancel_requested ? "cancelled" : "finished",
             (unsigned long)sent_lines, (unsigned long)total_lines);
    vTaskDelete(NULL);
}

static esp_err_t sd_mount(void)
{
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = CONFIG_UPRINT_SD_FREQ_KHZ;
    sdmmc_slot_config_t slot_config = SDMMC_SLOT_CONFIG_DEFAULT();
    slot_config.width = 4;
    slot_config.clk = (gpio_num_t)CONFIG_UPRINT_SD_CLK_GPIO;
    slot_config.cmd = (gpio_num_t)CONFIG_UPRINT_SD_CMD_GPIO;
    slot_config.d0 = (gpio_num_t)CONFIG_UPRINT_SD_D0_GPIO;
    slot_config.d1 = (gpio_num_t)CONFIG_UPRINT_SD_D1_GPIO;
    slot_config.d2 = (gpio_num_t)CONFIG_UPRINT_SD_D2_GPIO;
    slot_config.d3 = (gpio_num_t)CONFIG_UPRINT_SD_D3_GPIO;
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 4,
        .allocation_unit_size = 16 * 1024,
    };
    sdmmc_card_t *card = NULL;
    esp_err_t ret = esp_vfs_fat_sdmmc_mount("/sdcard", &host, &slot_config,
                                            &mount_config, &card);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "SD mounted: %s", card->cid.name);
    } else {
        ESP_LOGW(TAG, "SD mount failed: %s", esp_err_to_name(ret));
    }
    return ret;
}

static uint32_t count_lines(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        return 0;
    }
    uint32_t n = 0;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        n++;
    }
    fclose(f);
    return n;
}

static int list_cmd(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    DIR *d = opendir("/sdcard");
    if (!d) {
        printf("SD not mounted\n");
        return 1;
    }
    struct dirent *entry;
    while ((entry = readdir(d)) != NULL) {
        if (entry->d_type == DT_REG) {
            printf("%s\n", entry->d_name);
        }
    }
    closedir(d);
    return 0;
}

static int start_cmd(int argc, char **argv)
{
    if (argc != 2) {
        printf("usage: start <filename>\n");
        return 1;
    }
    if (!printer_attached) {
        printf("no printer attached\n");
        return 1;
    }
    if (print_state != UPRINT_IDLE) {
        printf("a print is already active\n");
        return 1;
    }
    char path[64];
    snprintf(path, sizeof(path), "/sdcard/%s", argv[1]);
    FILE *probe = fopen(path, "r");
    if (!probe) {
        printf("cannot open %s\n", path);
        return 1;
    }
    fclose(probe);
    total_lines = count_lines(path);
    sent_lines = 0;
    char *dup = strdup(path);
    if (!dup) {
        return 1;
    }
    xTaskCreate(print_task, "print", 4096, dup, 5, NULL);
    printf("printing %s (%lu lines)\n", argv[1], (unsigned long)total_lines);
    return 0;
}

static int pause_cmd(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    if (print_state == UPRINT_RUNNING) {
        print_state = UPRINT_PAUSED;
        printf("paused at line %lu\n", (unsigned long)sent_lines);
        return 0;
    }
    printf("not running\n");
    return 1;
}

static int resume_cmd(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    if (print_state == UPRINT_PAUSED) {
        print_state = UPRINT_RUNNING;
        printf("resumed at line %lu\n", (unsigned long)sent_lines);
        return 0;
    }
    printf("not paused\n");
    return 1;
}

static int cancel_cmd(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    if (print_state != UPRINT_IDLE) {
        cancel_requested = true;
        printf("cancelling...\n");
        return 0;
    }
    printf("nothing to cancel\n");
    return 1;
}

static int status_cmd(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    printf("printer: %s\n", printer_attached ? "attached" : "none");
    printf("state: %s\n", print_state == UPRINT_RUNNING ? "running" :
                         print_state == UPRINT_PAUSED ? "paused" : "idle");
    if (print_state != UPRINT_IDLE) {
        printf("file: %s\n", current_file);
        printf("progress: %lu/%lu lines\n", (unsigned long)sent_lines, (unsigned long)total_lines);
    }
    return 0;
}

void app_main(void)
{
    out_sem = xSemaphoreCreateBinary();
    in_sem = xSemaphoreCreateBinary();

    sd_mount();

    usb_host_config_t host_cfg = {
        .skip_phy_setup = false,
        .root_port_unpowered = false,
        .intr_flags = 0,
        .enum_filter_cb = NULL,
        .fifo_settings_custom = {0},
        .peripheral_map = BIT(0),
    };
    ESP_ERROR_CHECK(usb_host_install(&host_cfg));
    xTaskCreate(usb_lib_task, "usb_lib", 4096, NULL, CONFIG_UPRINT_HOST_PRIORITY, NULL);
    xTaskCreate(client_task, "usb_client", 4096, NULL, CONFIG_UPRINT_HOST_PRIORITY - 1, NULL);

    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "uprint>";
    repl_config.max_cmdline_length = 128;
    esp_console_dev_usb_serial_jtag_config_t dev_config =
        ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    esp_console_repl_t *repl = NULL;
    ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&dev_config, &repl_config, &repl));

    esp_console_register_help_command();
    const esp_console_cmd_t cmds[] = {
        {.command = "list", .help = "list  list G-code files on SD", .func = &list_cmd},
        {.command = "start", .help = "start <file>  print a G-code file", .func = &start_cmd},
        {.command = "pause", .help = "pause  pause the current print", .func = &pause_cmd},
        {.command = "resume", .help = "resume  resume the paused print", .func = &resume_cmd},
        {.command = "cancel", .help = "cancel  cancel the current print", .func = &cancel_cmd},
        {.command = "status", .help = "status  show printer and print state", .func = &status_cmd},
    };
    for (size_t i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++) {
        ESP_ERROR_CHECK(esp_console_cmd_register(&cmds[i]));
    }

    ESP_ERROR_CHECK(esp_console_start_repl(repl));
    ESP_LOGI(TAG, "uprint ready");
}

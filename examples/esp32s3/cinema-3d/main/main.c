#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "cinema_3d";

#define WIDTH 320
#define HEIGHT 240
#define FOV_HALF 0.6f
#define CAM_H 2.0f
#define FOCAL 120.0f
#define HORIZON 120
#define MARCH_MIN 1.0f
#define MARCH_MAX 40.0f
#define MARCH_STEP 0.5f
#define SUN_AZ 0.45f
#define SUN_ROW 64
#define SUN_RADIUS 16
#define SUN_ANG_RADIUS 0.06f
#define FLUSH_CHUNK_BYTES 4096

typedef struct {
    float x;
    float z;
    float yaw;
} camera_t;

static spi_device_handle_t dev_handle;
static SemaphoreHandle_t spi_mutex;
static SemaphoreHandle_t cam_mutex;
static camera_t g_camera;
static int g_strip_height = 120;

static uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((uint16_t)(r >> 3) << 11) |
                      ((uint16_t)(g >> 2) << 5) | (uint16_t)(b >> 3));
}

static uint16_t lerp_rgb(uint8_t r1, uint8_t g1, uint8_t b1,
                         uint8_t r2, uint8_t g2, uint8_t b2, float t)
{
    if (t < 0.0f) {
        t = 0.0f;
    } else if (t > 1.0f) {
        t = 1.0f;
    }
    return rgb565((uint8_t)(r1 + (r2 - r1) * t),
                  (uint8_t)(g1 + (g2 - g1) * t),
                  (uint8_t)(b1 + (b2 - b1) * t));
}

static float terrain_height(float x, float z)
{
    return 1.4f * sinf(x * 0.07f + z * 0.03f) +
           0.9f * sinf(x * 0.16f - z * 0.11f + 1.3f) +
           0.5f * sinf((x + z) * 0.23f + 2.1f);
}

static void send_cmd(uint8_t cmd)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_CINEMA_DC_GPIO, 0));
    spi_transaction_t trans = {
        .length = 8,
        .tx_buffer = &cmd,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
}

static void send_data(const uint8_t *data, size_t len)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_CINEMA_DC_GPIO, 1));
    spi_transaction_t trans = {
        .length = len * 8,
        .tx_buffer = data,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
}

static void send_cmd_data(uint8_t cmd, const uint8_t *data, size_t len)
{
    send_cmd(cmd);
    send_data(data, len);
}

static void set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t d[4];
    d[0] = (uint8_t)(x0 >> 8);
    d[1] = (uint8_t)x0;
    d[2] = (uint8_t)(x1 >> 8);
    d[3] = (uint8_t)x1;
    send_cmd_data(0x2A, d, 4);
    d[0] = (uint8_t)(y0 >> 8);
    d[1] = (uint8_t)y0;
    d[2] = (uint8_t)(y1 >> 8);
    d[3] = (uint8_t)y1;
    send_cmd_data(0x2B, d, 4);
}

static void init_display(void)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_CINEMA_RST_GPIO, 0));
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_CINEMA_RST_GPIO, 1));
    vTaskDelay(pdMS_TO_TICKS(10));
    send_cmd(0x01);
    vTaskDelay(pdMS_TO_TICKS(120));
    send_cmd(0x11);
    vTaskDelay(pdMS_TO_TICKS(120));
    uint8_t pixel_format[1] = {0x55};
    send_cmd_data(0x3A, pixel_format, 1);
    uint8_t madctl[1] = {0x48};
    send_cmd_data(0x36, madctl, 1);
    send_cmd(0x29);
}

static void put_pixel(uint8_t *fb, int x, int y, uint16_t color)
{
    size_t off = ((size_t)y * WIDTH + (size_t)x) * 2;
    fb[off] = (uint8_t)(color >> 8);
    fb[off + 1] = (uint8_t)color;
}

static void render_strip(uint8_t *fb, int y0, const camera_t *cam)
{
    int y1 = y0 + g_strip_height;
    for (int x = 0; x < WIDTH; x++) {
        float angle = cam->yaw + ((float)x - 160.0f) / 160.0f * FOV_HALF;
        int surface_row = HEIGHT;
        float best_d = MARCH_MAX;
        for (float d = MARCH_MIN; d <= MARCH_MAX; d += MARCH_STEP) {
            float wx = cam->x + sinf(angle) * d;
            float wz = cam->z + cosf(angle) * d;
            float h = terrain_height(wx, wz);
            int row = (int)(HORIZON + (CAM_H - h) * FOCAL / d);
            if (row < surface_row) {
                surface_row = row;
                best_d = d;
            }
        }
        uint16_t terrain_color =
            lerp_rgb(40, 220, 80, 36, 52, 78,
                     (best_d - MARCH_MIN) / (MARCH_MAX - MARCH_MIN));
        for (int y = y0; y < y1; y++) {
            uint16_t color;
            if (y < surface_row) {
                if (fabsf(angle - SUN_AZ) < SUN_ANG_RADIUS &&
                    y >= SUN_ROW - SUN_RADIUS && y <= SUN_ROW + SUN_RADIUS) {
                    color = rgb565(255, 224, 64);
                } else {
                    color = lerp_rgb(8, 16, 72, 125, 200, 251,
                                     (float)y / (float)HORIZON);
                }
            } else {
                color = terrain_color;
            }
            put_pixel(fb, x, y - y0, color);
        }
    }
}

static void flush_strip(uint8_t *fb, int y0)
{
    xSemaphoreTake(spi_mutex, portMAX_DELAY);
    set_window(0, (uint16_t)y0, WIDTH - 1,
               (uint16_t)(y0 + g_strip_height - 1));
    send_cmd(0x2C);
    size_t total = (size_t)g_strip_height * WIDTH * 2;
    static uint8_t chunk[FLUSH_CHUNK_BYTES];
    for (size_t off = 0; off < total; off += sizeof(chunk)) {
        size_t n = total - off < sizeof(chunk) ? total - off : sizeof(chunk);
        memcpy(chunk, fb + off, n);
        send_data(chunk, n);
    }
    xSemaphoreGive(spi_mutex);
}

static void render_task(void *pv_parameters)
{
    int strip = (int)(intptr_t)pv_parameters;
    int y0 = strip * g_strip_height;
    uint8_t *fb = malloc((size_t)g_strip_height * WIDTH * 2);
    if (fb == NULL) {
        ESP_LOGE(TAG, "Strip %d framebuffer allocation failed", strip);
        vTaskDelete(NULL);
    }
    uint32_t frames = 0;
    TickType_t fps_start = xTaskGetTickCount();
    while (1) {
        camera_t cam;
        xSemaphoreTake(cam_mutex, portMAX_DELAY);
        if (strip == 0) {
            g_camera.z += 0.5f;
            g_camera.yaw = 0.25f * sinf(g_camera.z * 0.05f);
        }
        cam = g_camera;
        xSemaphoreGive(cam_mutex);
        render_strip(fb, y0, &cam);
        flush_strip(fb, y0);
        frames++;
        if (frames >= 60) {
            TickType_t now = xTaskGetTickCount();
            double elapsed = (double)(now - fps_start) * portTICK_PERIOD_MS;
            if (elapsed > 0.0) {
                ESP_LOGI(TAG, "Strip %d FPS: %.1f", strip,
                         60.0 * 1000.0 / elapsed);
            }
            frames = 0;
            fps_start = now;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void app_main(void)
{
    spi_mutex = xSemaphoreCreateMutex();
    cam_mutex = xSemaphoreCreateMutex();
    configASSERT(spi_mutex != NULL && cam_mutex != NULL);

    if (CONFIG_CINEMA_STRIP_HEIGHT <= 0 ||
        HEIGHT % CONFIG_CINEMA_STRIP_HEIGHT != 0 ||
        HEIGHT / CONFIG_CINEMA_STRIP_HEIGHT != 2) {
        ESP_LOGW(TAG,
                 "Invalid strip height %d, falling back to 120 rows",
                 CONFIG_CINEMA_STRIP_HEIGHT);
        g_strip_height = 120;
    } else {
        g_strip_height = CONFIG_CINEMA_STRIP_HEIGHT;
    }

    spi_bus_config_t bus_cfg = {
        .mosi_io_num = CONFIG_CINEMA_MOSI_GPIO,
        .sclk_io_num = CONFIG_CINEMA_SCK_GPIO,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4096,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_cfg,
                                       SPI_DMA_CH_AUTO));
    spi_device_interface_config_t dev_cfg = {
        .mode = 0,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = CONFIG_CINEMA_CLOCK_HZ,
        .spics_io_num = CONFIG_CINEMA_CS_GPIO,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_cfg, &dev_handle));

    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_CINEMA_DC_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_CINEMA_RST_GPIO,
                                       GPIO_MODE_OUTPUT));

    init_display();
    ESP_LOGI(TAG,
             "Cinema 3D ready: SCK GPIO %d, MOSI %d, DC %d, RST %d, CS %d, "
             "%d Hz, strip %d rows",
             CONFIG_CINEMA_SCK_GPIO, CONFIG_CINEMA_MOSI_GPIO,
             CONFIG_CINEMA_DC_GPIO, CONFIG_CINEMA_RST_GPIO,
             CONFIG_CINEMA_CS_GPIO, CONFIG_CINEMA_CLOCK_HZ, g_strip_height);

    xTaskCreatePinnedToCore(render_task, "render_top", 8192, (void *)0, 5,
                            NULL, 0);
    xTaskCreatePinnedToCore(render_task, "render_bottom", 8192, (void *)1,
                            5, NULL, 1);
}

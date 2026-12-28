#include <inttypes.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "gpio_interrupt";

static QueueHandle_t gpio_evt_queue;

static void IRAM_ATTR gpio_isr_handler(void *arg)
{
    uint32_t gpio_num = (uint32_t)arg;
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(gpio_evt_queue, &gpio_num, &woken);
    if (woken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

static void gpio_task(void *arg)
{
    (void)arg;
    uint32_t count = 0;
    uint32_t gpio_num;
    while (xQueueReceive(gpio_evt_queue, &gpio_num, portMAX_DELAY)) {
        int level = gpio_get_level(gpio_num);
        count++;
        ESP_LOGI(TAG, "Interrupt #%u: GPIO %u level %d (%s)",
                 count, gpio_num, level,
                 level == 0 ? "press (falling edge)" : "release (rising edge)");
    }
}

void app_main(void)
{
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_ANYEDGE,
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = 1ULL << CONFIG_GPIO_INTERRUPT_GPIO,
        .pull_up_en = 1,
        .pull_down_en = 0,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));

    gpio_evt_queue = xQueueCreate(10, sizeof(uint32_t));
    xTaskCreate(gpio_task, "gpio_interrupt_task", 2048, NULL, 10, NULL);

    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    ESP_ERROR_CHECK(gpio_isr_handler_add(CONFIG_GPIO_INTERRUPT_GPIO,
                                         gpio_isr_handler,
                                         (void *)(uint32_t)CONFIG_GPIO_INTERRUPT_GPIO));

    ESP_LOGI(TAG, "Listening on GPIO %d (pull-up, any edge)",
             CONFIG_GPIO_INTERRUPT_GPIO);
}

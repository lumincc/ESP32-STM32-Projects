# pwm — ESP32-S3

Drives an LED with LEDC PWM as a breathing light: the duty ramps
up and down between 0 and full scale, and each duty change is
logged with `ESP_LOGI`.

## Pin

| Signal | Default | Config |
| --- | --- | --- |
| LED output | GPIO 13 | `CONFIG_PWM_GPIO` |
| PWM frequency | 4000 Hz | `CONFIG_PWM_FREQUENCY_HZ` |

Timer 0, low-speed mode, channel 0, 13-bit duty resolution.
Change the pin or frequency with `idf.py menuconfig` under
*PWM Configuration*, or edit `sdkconfig.defaults`.

## Build / flash

```bash
source ~/esp/esp-idf/export.sh
idf.py build
idf.py flash monitor   # flashing is performed by the operator
```

Target is `esp32s3`, set in `sdkconfig.defaults`. Do not flash or
reset from an automated session; flashing and reset are operator
actions.

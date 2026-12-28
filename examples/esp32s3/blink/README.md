# blink — ESP32-S3

Blinks a GPIO-driven LED on an ESP32-S3. The GPIO toggles every 500 ms
(default) and each state change is logged with `ESP_LOGI`.

## Pin

| Signal | Default | Config |
| --- | --- | --- |
| LED GPIO | GPIO 13 | `CONFIG_BLINK_GPIO` |
| Toggle period | 500 ms | `CONFIG_BLINK_PERIOD_MS` |

Change the pin or period with `idf.py menuconfig` under
*Blink Configuration*, or edit `sdkconfig.defaults`.

## Build / flash

```bash
source ~/esp/esp-idf/export.sh
idf.py build
idf.py flash monitor   # flashing is performed by the operator
```

Target is `esp32s3`, set in `sdkconfig.defaults`. Do not flash or reset
from an automated session; flashing and reset are operator actions.

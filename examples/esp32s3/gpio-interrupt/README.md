# gpio-interrupt — ESP32-S3

Logs GPIO interrupt triggers on the serial console. The input is a
pull-up GPIO; a button wired to GND produces a falling edge on press
and a rising edge on release. The ISR posts the GPIO number to a
queue and a task logs each trigger with `ESP_LOGI`.

## Pin

| Signal | Default | Config |
| --- | --- | --- |
| Button input | GPIO 14 | `CONFIG_GPIO_INTERRUPT_GPIO` |

Wire a push button between GPIO 14 and GND. Change the pin with
`idf.py menuconfig` under *GPIO Interrupt Configuration*, or edit
`sdkconfig.defaults`.

## Build / flash

```bash
source ~/esp/esp-idf/export.sh
idf.py build
idf.py flash monitor   # flashing is performed by the operator
```

Target is `esp32s3`, set in `sdkconfig.defaults`. Do not flash or
reset from an automated session; flashing and reset are operator
actions.

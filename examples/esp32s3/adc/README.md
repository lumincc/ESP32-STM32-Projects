# adc — ESP32-S3

Reads a voltage on GPIO 1 (ADC1 channel 0) with the ADC one-shot
driver and prints the raw value and, when calibration is available,
the calibrated voltage in millivolts with `ESP_LOGI`.

## Pin

| Signal | Default | Config |
| --- | --- | --- |
| ADC input | GPIO 1 (ADC1 channel 0) | `CONFIG_ADC_GPIO` |
| Sample interval | 1000 ms | `CONFIG_ADC_INTERVAL_MS` |

Attenuation is 12 dB. If the eFuse calibration data is not burnt,
only raw values are printed. Change the interval with `idf.py
menuconfig` under *ADC Configuration*, or edit `sdkconfig.defaults`.
GPIO 1 is the only input wired up in this instance.

## Build / flash

```bash
source ~/esp/esp-idf/export.sh
idf.py build
idf.py flash monitor   # flashing is performed by the operator
```

Target is `esp32s3`, set in `sdkconfig.defaults`. Do not flash or
reset from an automated session; flashing and reset are operator
actions.

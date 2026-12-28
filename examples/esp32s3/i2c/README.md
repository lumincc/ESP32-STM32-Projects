# i2c — ESP32-S3

Scans the I2C bus for devices at addresses 0x20–0x7F and prints
each responding address with `ESP_LOGI`. The scan repeats at the
configured interval. A scan with no responding devices prints
"No devices found" — that result is a bus observation, not proof
that no device is wired up.

## Pins

| Signal | Default | Config |
| --- | --- | --- |
| SDA | GPIO 8 | `CONFIG_I2C_SDA_GPIO` |
| SCL | GPIO 9 | `CONFIG_I2C_SCL_GPIO` |
| Frequency | 100000 Hz | `CONFIG_I2C_FREQUENCY_HZ` |
| Scan interval | 10000 ms | `CONFIG_I2C_SCAN_INTERVAL_MS` |

Port I2C_NUM_0, internal pull-ups enabled. Change the pins or
frequency with `idf.py menuconfig` under *I2C Scan Configuration*,
or edit `sdkconfig.defaults`.

## Build / flash

```bash
source ~/esp/esp-idf/export.sh
idf.py build
idf.py flash monitor   # flashing is performed by the operator
```

Target is `esp32s3`, set in `sdkconfig.defaults`. Do not flash or
reset from an automated session; flashing and reset are operator
actions.

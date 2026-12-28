# ble — ESP32-S3

BLE GATT server with advertising, built on NimBLE (ESP32-S3 has
no classic Bluetooth). One GATT service (UUID 0x1234) exposes one
readable characteristic (UUID 0x5678) whose value is
`"lane-esp32"`. The device advertises as `lane-esp32-ble`
(500 ms interval) and logs advertising and registration events
with `ESP_LOGI` / `ESP_LOGD`.

## Configuration

| Setting | Default | Config |
| --- | --- | --- |
| Device name | `lane-esp32-ble` | `CONFIG_BLE_DEVICE_NAME` |
| Service UUID | 0x1234 | (in `main/main.c`) |
| Characteristic UUID | 0x5678 | (in `main/main.c`) |

Change the device name with `idf.py menuconfig` under
*BLE Configuration*, or edit `sdkconfig.defaults`.

## Build / flash

```bash
source ~/esp/esp-idf/export.sh
idf.py build
idf.py flash monitor   # flashing is performed by the operator
```

Target is `esp32s3`, set in `sdkconfig.defaults`. Do not flash or
reset from an automated session; flashing and reset are operator
actions.

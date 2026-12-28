# spi — ESP32-S3

SPI transmission self-test without any external device. A known
16-byte pattern is transmitted on SPI2 and the bytes received on
MISO are logged and compared with the transmitted pattern.

Wire MOSI (GPIO 11) to MISO (GPIO 9) with a jumper to make the
loopback: then RX matches TX and the log reports "Loopback OK".
Without a jumper, the received bytes are whatever the open MISO
line sees, and the log reports a mismatch — that result is
INCONCLUSIVE, not proof the bus works.

## Pins

| Signal | Default | Config |
| --- | --- | --- |
| MOSI | GPIO 11 | `CONFIG_SPI_MOSI_GPIO` |
| MISO | GPIO 9 | `CONFIG_SPI_MISO_GPIO` |
| SCK | GPIO 12 | `CONFIG_SPI_SCK_GPIO` |
| CS | GPIO 10 | `CONFIG_SPI_CS_GPIO` |
| Clock | 1000000 Hz | `CONFIG_SPI_CLOCK_HZ` |
| Test interval | 5000 ms | `CONFIG_SPI_TEST_INTERVAL_MS` |

Host: SPI2, mode 0, DMA channel auto. Change the pins or clock
with `idf.py menuconfig` under *SPI Loopback Configuration*, or
edit `sdkconfig.defaults`.

## Build / flash

```bash
source ~/esp/esp-idf/export.sh
idf.py build
idf.py flash monitor   # flashing is performed by the operator
```

Target is `esp32s3`, set in `sdkconfig.defaults`. Do not flash or
reset from an automated session; flashing and reset are operator
actions.

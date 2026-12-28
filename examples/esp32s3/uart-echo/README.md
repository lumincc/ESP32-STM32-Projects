# uart-echo — ESP32-S3

Echoes bytes received on UART1 back to the sender. Connect an external
3.3 V USB-to-serial device to UART1; bytes typed on that interface are
written back on the same interface.

## Pins

| Signal | Default | Config |
| --- | --- | --- |
| UART port | UART1 | `CONFIG_UART_ECHO_PORT_NUM` |
| TX (TxD) | GPIO 17 | `CONFIG_UART_ECHO_TXD` |
| RX (RxD) | GPIO 16 | `CONFIG_UART_ECHO_RXD` |
| Baud rate | 115200 | `CONFIG_UART_ECHO_BAUD_RATE` |
| Ground | GND | — |

UART0 is the USB serial console and is not used here. Change the port,
pins, or baud rate with `idf.py menuconfig` under *UART Echo
Configuration*, or edit `sdkconfig.defaults`.

## Build / flash

```bash
source ~/esp/esp-idf/export.sh
idf.py build
idf.py flash monitor   # flashing is performed by the operator
```

Target is `esp32s3`, set in `sdkconfig.defaults`. Do not flash or reset
from an automated session; flashing and reset are operator actions.

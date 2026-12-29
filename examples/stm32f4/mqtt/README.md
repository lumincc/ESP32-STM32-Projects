# mqtt — STM32F407 MQTT publish/subscribe via Wi-Fi passthrough

## 目的

Connect a Wi-Fi module over USART1, open a TCP connection to an
MQTT broker, send a publish payload, then passthrough bytes
between USART1 and the USART2 console for subscribe traffic.

## 原理

USART1 (PA9/PA10, `GPIO_AF7_USART1`, 115200 8N1) talks to the
Wi-Fi module. At startup it sends `AT`, `AT+CWMODE=1`,
`AT+CWJAP`, `AT+CIPSTART` to a broker at 192.168.1.10:1883,
then `AT+CIPSEND` and a text payload. Responses echo to
USART2 (PA2/PA3, 115200 8N1). The main loop forwards single
bytes both ways between the two UARTs, so broker messages
appear on the console and console input reaches the module.
Independent rewrite; reference the local STM32 tutorial archive
Hardware/MQTT direction (F103 bare-metal to F4 HAL porting
approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX (Wi-Fi RX) | PA9 | Wi-Fi module UART |
| USART1 RX (Wi-Fi TX) | PA10 | Wi-Fi module UART |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `mqtt ready`, then AT response lines.
The publish payload is sent to the broker; subsequent bytes
between USART1 and USART2 are forwarded in both directions.
Edit the SSID, password, and broker address in `main.c` before
flashing.

## 构建

```sh
cmake -S examples/stm32f4/mqtt -B build/mqtt \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/mqtt
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
Wi-Fi module wired to PA9/PA10 and a reachable MQTT broker, and
check `AT` and connection responses on USART2.

## 状态

Build VERIFIED (Round 24). Hardware INCONCLUSIVE — MQTT broker
and Wi-Fi module availability were not confirmed and flashing/
publishing were not run.

## 深度文档（Round 43）

### 原理与数据流

Two UARTs run in a poll-only design. USART1 (PA9/PA10,
115200 8N1) talks to the Wi-Fi module with a fixed AT
sequence through `send_command()`: `AT`, `AT+CWMODE=1`,
`AT+CWJAP="myssid","mypassword"` (2 s wait),
`AT+CIPSTART="TCP","192.168.1.10",1883` (1 s wait),
then `AT+CIPSEND=14` and a raw text payload
`MQTT PUBLISH\r\n`. Each command's response is read with
`wifi_read_line()` (100 ms per-byte timeout) and echoed
over USART2. After the setup the main loop byte-pumps
both directions like `esp8266`: every 10 ms it forwards
one byte from USART1 to USART2 (100 ms timeout) and one
byte from USART2 to USART1 (10 ms timeout). The payload
is plain text, not a binary MQTT packet — this is a
transport skeleton, not a protocol client.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| USART1 TX | PA9 | `GPIO_AF7_USART1` | Wi-Fi module, 115200 8N1 |
| USART1 RX | PA10 | `GPIO_AF7_USART1` | Wi-Fi module, 115200 8N1 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | console, 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | console, 115200 8N1 |
| Device | Wi-Fi module | AT | TCP client, port 1883 |

### 关键参数与调优

- SSID, password, broker IP, and port are hard-coded
  (`myssid` / `mypassword` / `192.168.1.10` / 1883) —
  edit them before use; there is no configuration layer.
- `AT+CIPSEND=14` matches the 14-byte payload
  (`MQTT PUBLISH\r\n`); changing the payload requires
  updating the length.
- Wait times are fixed (200 ms, 2 s, 1 s, 200 ms, 500 ms)
  and response parsing is a single line read — a slow
  module truncates the echo, not the connection.
- The byte pump is the same as `esp8266`: console input
  goes to the module, module output goes to the console.
- No MQTT CONNECT/PUBLISH packet encoding is present;
  a real client needs the MQTT wire format on top of
  the TCP transport.

### 预期输出与故障排查

- Expected: `mqtt ready`, then the AT responses echoed,
  then a console passthrough session.
- No `AT` response: module not powered, PA9/PA10 swapped,
  or baud mismatch — check power first.
- `AT+CWJAP` fails: wrong SSID/password or the network
  is out of range — the TCP step then fails too.
- Connection refused at `AT+CIPSTART`: broker IP/port
  wrong or the broker is not listening on 1883.
- Payload never arrives: `AT+CIPSEND` length mismatch
  with the actual payload bytes.
- No `mqtt ready`: board not flashed or USART2 not
  attached.

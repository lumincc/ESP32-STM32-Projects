# one-net — STM32F407 OneNET cloud passthrough

## 目的

Connect a Wi-Fi module over USART1, open a TCP connection to
the OneNET platform, send a JSON payload, then passthrough
bytes between USART1 and the USART2 console.

## 原理

USART1 (PA9/PA10, `GPIO_AF7_USART1`, 115200 8N1) talks to the
Wi-Fi module. At startup it sends `AT`, `AT+CWMODE=1`,
`AT+CWJAP`, `AT+CIPSTART` to `api.onenet.clouddb.com:6001`,
then `AT+CIPSEND` and a JSON payload. Responses echo to
USART2 (PA2/PA3, 115200 8N1). The main loop forwards single
bytes both ways between the two UARTs, so platform messages
appear on the console and console input reaches the module.
Independent rewrite; reference the local STM32 tutorial archive
Hardware/OneNET direction (F103 bare-metal to F4 HAL porting
approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX (Wi-Fi RX) | PA9 | Wi-Fi module UART |
| USART1 RX (Wi-Fi TX) | PA10 | Wi-Fi module UART |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `one-net ready`, then AT response
lines. The JSON payload is sent to the platform; subsequent
bytes between USART1 and USART2 are forwarded in both
directions. Edit the SSID, password, and device payload in
`main.c` before flashing.

## 构建

```sh
cmake -S examples/stm32f4/one-net -B build/one-net \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/one-net
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
Wi-Fi module wired to PA9/PA10 and a OneNET account, and check
`AT` and connection responses on USART2.

## 状态

Build VERIFIED (Round 26). Hardware INCONCLUSIVE — OneNET
account and Wi-Fi module availability were not confirmed and
flashing/publishing were not run.

## 深度文档（Round 44）

### 原理与数据流

Two UARTs run in a poll-only design. USART1 (PA9/PA10,
115200 8N1) talks to the Wi-Fi module with a fixed AT
sequence through `send_command()`: `AT`, `AT+CWMODE=1`,
`AT+CWJAP="myssid","mypassword"` (2 s wait),
`AT+CIPSTART="TCP","api.onenet.clouddb.com",6001`
(1 s wait), then `AT+CIPSEND=20` and a JSON payload
`{"device":"test"}\r\n`. Each command's response is read
with `wifi_read_line()` (100 ms per-byte timeout) and
echoed over USART2. After the setup the main loop
byte-pumps both directions like `esp8266` and `mqtt`:
every 10 ms it forwards one byte from USART1 to USART2
(100 ms timeout) and one byte from USART2 to USART1
(10 ms timeout). The payload is a plain JSON string sent
over a raw TCP connection — no OneNET protocol framing
(there is no MQTT or HTTP wrapper in this build).

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| USART1 TX | PA9 | `GPIO_AF7_USART1` | Wi-Fi module, 115200 8N1 |
| USART1 RX | PA10 | `GPIO_AF7_USART1` | Wi-Fi module, 115200 8N1 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | console, 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | console, 115200 8N1 |
| Device | Wi-Fi module | AT | TCP client, port 6001 |

### 关键参数与调优

- SSID, password, host, and port are hard-coded
  (`myssid` / `mypassword` / `api.onenet.clouddb.com` /
  6001) — edit them before use; there is no configuration
  layer.
- `AT+CIPSEND=20` matches the 20-byte payload
  (`{"device":"test"}\r\n`); changing the payload
  requires updating the length.
- Wait times are fixed (200 ms, 2 s, 1 s, 200 ms) and
  response parsing is a single line read — a slow
  module truncates the echo, not the connection.
- The byte pump is the same as `esp8266` and `mqtt`:
  console input goes to the module, module output goes
  to the console.
- OneNET expects a protocol (MQTT or HTTP) on port
  6001; this build sends raw JSON, so the platform
  will not accept the payload as-is.

### 预期输出与故障排查

- Expected: `one-net ready`, then the AT responses
  echoed, then a console passthrough session.
- No `AT` response: module not powered, PA9/PA10 swapped,
  or baud mismatch — check power first.
- `AT+CWJAP` fails: wrong SSID/password or the network
  is out of range — the TCP step then fails too.
- Connection refused at `AT+CIPSTART`: host/port wrong
  or DNS resolution failed on the module.
- Payload never arrives: `AT+CIPSEND` length mismatch
  with the actual payload bytes.
- No `one-net ready`: board not flashed or USART2 not
  attached.

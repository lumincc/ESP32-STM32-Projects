# ec600k — STM32F407 LTE gateway

## 目的

Drive an EC600K 4G LTE module over USART1 and collect temperature/
humidity from an XY-MD02 sensor over USART2 RS485. Temperature/
humidity collection is the main path; 4G attach is optional.

## 原理

PA9/PA10 are `GPIO_AF7_USART1` at 115200 8N1 for EC600K AT
commands: `AT`, `AT+CGATT=1`, and `AT+CGDCONT=1,"IP","CMNET"`.
PA2/PA3 are `GPIO_AF7_USART2` at 9600 8N1 for the XY-MD02
RS485 Modbus-style query (unit 0x01, function 0x03, registers
0x0000-0x0001). Responses are parsed as big-endian humidity and
temperature values and printed over USART2. No FreeRTOS is used:
both UARTs are polled. Independent rewrite; reference
mjmokhtar/STM32F407VETx-EC600K-IoT (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX | PA9 | EC600K module |
| USART1 RX | PA10 | EC600K module |
| USART2 TX | PA2 | XY-MD02 RS485 |
| USART2 RX | PA3 | XY-MD02 RS485 |

## 预期行为

After flashing, UART prints `ec600k ready`, the first AT response,
then every 2 s prints `humidity=NNNNN` and `temp=NNNNN`, or
`xy fail` when the sensor does not answer.

## 构建

```sh
cmake -S examples/stm32f4/ec600k -B build/ec600k \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ec600k
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with an EC600K
module (with SIM) on PA9/PA10 and an XY-MD02 on PA2/PA3.

## 状态

Build VERIFIED (Round 12). Hardware INCONCLUSIVE — EC600K module and
SIM availability were not confirmed and flashing/AT/RS485 traffic
were not run.

## 深度文档

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| USART1 TX | PA9 | `GPIO_AF7_USART1` | EC600K, 115200 8N1 |
| USART1 RX | PA10 | `GPIO_AF7_USART1` | EC600K, 115200 8N1 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | XY-MD02 RS485, 9600 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | XY-MD02 RS485, 9600 8N1 |

### 关键参数与调优

- EC600K commands: `AT`, `AT+CGATT=1`, `AT+CGDCONT=1,"IP","CMNET"`.
- XY-MD02 query: unit 0x01, function 0x03, registers 0x0000-0x0001, 5-byte frame.
- Response: 9 bytes, humidity big-endian bytes 3-4, temperature bytes 5-6.
- Poll interval: 2 s; receive timeout 500 ms.

### 故障排查

- No `ec600k ready`: board not flashed or USART2 not attached.
- No AT response: EC600K not powered, SIM missing, or PA9/PA10 swapped.
- `xy fail`: RS485 not wired, baud not 9600, or sensor absent.

## 深度文档（Round 33）

### 原理与数据流

The EC600K 4G LTE module is driven over USART1 (PA9/PA10,
115200 8N1) with AT commands: `AT` (modem check),
`AT+CGATT=1` (attach to cellular network) and
`AT+CGDCONT=1,"IP","CMNET"` (PDP context). The main path is
temperature/humidity collection from an XY-MD02 sensor over
USART2 (PA2/PA3, 9600 8N1) via RS485: a 5-byte Modbus-style
query (unit 0x01, function 0x03, registers 0x0000-0x0001) is
sent every 2 s; the 9-byte response is parsed as big-endian
humidity (bytes 3-4) and temperature (bytes 5-6) and printed
over USART2. Both UARTs are polled — no FreeRTOS, no
interrupts. 4G attach is optional; the sensor path works
without a SIM.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| USART1 TX | PA9 | `GPIO_AF7_USART1` | EC600K, 115200 8N1 |
| USART1 RX | PA10 | `GPIO_AF7_USART1` | EC600K, 115200 8N1 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | XY-MD02 RS485, 9600 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | XY-MD02 RS485, 9600 8N1 |
| Device | EC600K | AT | SIM required for 4G |
| Device | XY-MD02 | RS485 | unit 0x01, function 0x03 |

### 关键参数与调优

- EC600K commands: `AT`, `AT+CGATT=1`,
  `AT+CGDCONT=1,"IP","CMNET"` (change the APN to the
  operator's APN before use).
- XY-MD02 query: unit 0x01, function 0x03, registers
  0x0000-0x0001, 5-byte frame.
- Response: 9 bytes, humidity big-endian bytes 3-4,
  temperature bytes 5-6.
- Poll interval: 2 s; receive timeout 500 ms.
- USART1 and USART2 baud rates must stay distinct (115200
  vs 9600); matching the sensor's baud is mandatory.

### 预期输出与故障排查

- Expected: `ec600k ready`, first AT response, then every 2 s
  `humidity=NNNNN` and `temp=NNNNN`, or `xy fail`.
- No `ec600k ready`: board not flashed or USART2 not attached.
- No AT response: EC600K not powered, SIM missing, or
  PA9/PA10 swapped — check power and wiring first.
- `xy fail`: RS485 not wired, baud not 9600, or sensor
  absent — confirm the 9600 8N1 setting and DE/RE wiring.
- AT answers but 4G attach fails: SIM not inserted or APN
  mismatch — the sensor path still runs.

## 深度文档（Round 36）

### 原理与数据流

Two UARTs run in a poll-only design. USART1 (PA9/PA10,
115200 8N1) drives the EC600K: `ec600k_write()` sends
`AT\r\n`, then `ec600k_read_line()` reads one line with a
100 ms per-byte timeout and echoes it over USART2; then
`AT+CGATT=1\r\n` and `AT+CGDCONT=1,"IP","CMNET"\r\n` are
sent with 200 ms delays between them. USART2 (PA2/PA3,
9600 8N1) polls the XY-MD02 every 2 s: `xy_md02_query()`
sends the 5-byte frame `{0x01, 0x03, 0x00, 0x00, 0x02}`,
waits 500 ms for a 9-byte response, and parses humidity
from bytes 3-4 and temperature from bytes 5-6 as
big-endian `uint16` values printed zero-padded to 5
digits. On a receive timeout it prints `xy fail`. There
are no interrupts, no DMA, and no FreeRTOS. The AT echo
line goes to USART2, which is also the XY-MD02 bus — the
two share the port, so modem text and sensor prints
interleave on the same terminal.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| USART1 TX | PA9 | `GPIO_AF7_USART1` | EC600K, 115200 8N1 |
| USART1 RX | PA10 | `GPIO_AF7_USART1` | EC600K, 115200 8N1 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | XY-MD02 RS485, 9600 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | XY-MD02 RS485, 9600 8N1 |
| Device | EC600K | AT | SIM required for 4G |
| Device | XY-MD02 | RS485 | unit 0x01, function 0x03 |

### 关键参数与调优

- EC600K commands: `AT`, `AT+CGATT=1`,
  `AT+CGDCONT=1,"IP","CMNET"` — replace `CMNET` with the
  operator's APN before use; the code does not check the
  `AT+CGATT=1` response.
- `ec600k_read_line()` stops at `\n` or after a 100 ms
  byte timeout; a slow modem response truncates the echo.
- XY-MD02 query: unit 0x01, function 0x03, registers
  0x0000-0x0001, 5-byte frame; response 9 bytes, humidity
  big-endian bytes 3-4, temperature bytes 5-6.
- Poll interval: 2 s; receive timeout 500 ms. Shortening
  the timeout risks false `xy fail` on a slow sensor.
- USART1 and USART2 baud rates must stay distinct (115200
  vs 9600); matching the sensor's baud is mandatory.

### 预期输出与故障排查

- Expected: `ec600k ready`, first AT response echoed, then
  every 2 s `humidity=NNNNN` and `temp=NNNNN`, or `xy fail`.
- No `ec600k ready`: board not flashed or USART2 not attached.
- No AT response: EC600K not powered, SIM missing, or
  PA9/PA10 swapped — check power and wiring first.
- `xy fail`: RS485 not wired, baud not 9600, or sensor
  absent — confirm the 9600 8N1 setting and DE/RE wiring.
- AT answers but 4G attach fails: SIM not inserted or APN
  mismatch — the sensor path still runs.

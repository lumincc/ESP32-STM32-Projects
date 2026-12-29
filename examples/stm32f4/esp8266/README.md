# esp8266 — STM32F407 ESP8266 Wi-Fi passthrough

## 目的

Send AT commands to an ESP8266 module over USART1, then passthrough
bytes between USART1 and the USART2 debug console.

## 原理

USART1 (PA9/PA10, `GPIO_AF7_USART1`, 115200 8N1) talks to the
ESP8266. At startup it sends `AT`, `AT+CWMODE=1`, and `AT+CWLAP`,
echoing the first response to USART2 (PA2/PA3, 115200 8N1). The
main loop forwards single bytes both ways between the two UARTs,
so AT commands typed on the console reach the module and module
responses appear on the console. Independent rewrite; reference
the local STM32 tutorial archive Hardware/ESP8266 direction
(F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX (ESP8266 RX) | PA9 | ESP8266 module UART |
| USART1 RX (ESP8266 TX) | PA10 | ESP8266 module UART |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `esp8266 ready`, then the module's
`AT` response line. Bytes typed on USART2 appear on the ESP8266,
and bytes from the ESP8266 appear on USART2.

## 构建

```sh
cmake -S examples/stm32f4/esp8266 -B build/esp8266 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/esp8266
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
ESP8266 module wired to PA9/PA10 and check `AT` responses on
USART2.

## 状态

Build VERIFIED (Round 20). Hardware INCONCLUSIVE — ESP8266 module
availability was not confirmed and flashing/passthrough were not
run.

## 深度文档（Round 42）

### 原理与数据流

Two UARTs run in a poll-only design. USART1 (PA9/PA10,
115200 8N1) talks to the ESP8266: `esp_write("AT\r\n")`
then `esp_read_line()` reads one line with a 100 ms
per-byte timeout and echoes it over USART2; then
`AT+CWMODE=1\r\n` (station mode) and `AT+CWLAP\r\n` are
sent with 200 ms delays. The main loop then byte-pumps
both directions: every 10 ms it tries to read one byte
from USART1 (100 ms timeout) and forward it to USART2,
then reads one byte from USART2 (10 ms timeout) and
forwards it to USART1. No interrupts, no DMA, no
FreeRTOS. The console (USART2) therefore sees the module's
output and can type AT commands directly into the module.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| USART1 TX | PA9 | `GPIO_AF7_USART1` | ESP8266, 115200 8N1 |
| USART1 RX | PA10 | `GPIO_AF7_USART1` | ESP8266, 115200 8N1 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | console, 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | console, 115200 8N1 |
| Device | ESP8266 | AT | station mode, scan |

### 关键参数与调优

- Both UARTs run at 115200 8N1 — the ESP8266 module's
  factory default; modules reflashed to a different baud
  need both sides changed together.
- `esp_read_line()` stops at `\n` or after a 100 ms byte
  timeout; a slow module response truncates the echo.
- The byte pump uses a 100 ms receive timeout on USART1
  and 10 ms on USART2, so the console direction is the
  slower one; a full-duplex terminal sees roughly
  10 ms latency per byte.
- `AT+CWLAP` output is long and unparsed — it streams
  through the byte pump to the console as-is.
- The module needs a clean 3.3 V supply (about 300 mA
  peak); a weak regulator resets the module mid-scan.

### 预期输出与故障排查

- Expected: `esp8266 ready`, the `AT` response echoed,
  then `AT+CWLAP` scan results streaming on the console.
- No `AT` response: module not powered, PA9/PA10 swapped,
  or baud mismatch — check power first.
- Console input does not reach the module: the USART2
  receive timeout (10 ms) is too short, or the byte pump
  is stuck on the USART1 side.
- Module resets during `AT+CWLAP`: supply current
  insufficient — add a 470-1000 µF capacitor on 3.3 V.
- No `esp8266 ready`: board not flashed or USART2 not
  attached.

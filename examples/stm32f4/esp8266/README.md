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

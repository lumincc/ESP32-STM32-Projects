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

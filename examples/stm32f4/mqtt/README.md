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

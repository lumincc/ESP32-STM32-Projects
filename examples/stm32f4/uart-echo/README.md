# uart-echo — STM32F407 USART2

## 目的

Echo every byte received on USART2 back over the same UART.

## 原理

PA2/PA3 are configured as `GPIO_AF7_USART2` alternate-function push-pull.
`HAL_UART_Init()` sets USART2 to 115200 baud, 8N1, TX/RX, no flow
control. The loop calls blocking `HAL_UART_Receive()` for one byte and
then `HAL_UART_Transmit()` for the same byte. `stm32f4xx_hal_msp.c`
enables the USART2 and GPIOA clocks.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, bytes sent to the serial port are echoed back one byte
at a time. Example: sending `hello` returns `hello`.

## 构建

```sh
cmake -S examples/stm32f4/uart-echo -B build/uart-echo \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/uart-echo
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with a serial
monitor, or with `tools/serial-echo-check.py` if available.

## 状态

Build VERIFIED (Round 2). Hardware echo INCONCLUSIVE — flashing and
serial verification were not run.

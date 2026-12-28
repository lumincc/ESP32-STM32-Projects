# tim — STM32F407 TIM2 1 Hz interrupt

## 目的

Generate about a 1 Hz timer interrupt on TIM2 and print a tick count
over UART.

## 原理

`HAL_TIM_Base_Init()` sets TIM2 prescaler 15 and period 999999 (up
counter). `HAL_TIM_Base_Start_IT()` starts the timer in interrupt mode;
`TIM2_IRQHandler()` calls `HAL_TIM_IRQHandler()`, and
`HAL_TIM_PeriodElapsedCallback()` increments the count and prints
`tick=XXXX` over USART2 (PA2/PA3, 115200 8N1). At the reset clock
(16 MHz HSI) this is about 1 Hz.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART2 TX | PA2 | No output pin; no external device needed |
| USART2 RX | PA3 | No output pin; no external device needed |

## 预期行为

After flashing, UART prints `ready`, then about once per second a line
such as `tick=0001`.

## 构建

```sh
cmake -S examples/stm32f4/tim -B build/tim \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/tim
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify by watching the
tick lines arrive about once per second.

## 状态

Build VERIFIED (Round 4). Hardware tick rate INCONCLUSIVE — flashing
and timing observation were not run.

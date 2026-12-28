# tim2-input-capture — STM32F407 TIM2 PA0 speed

## 目的

Measure period and frequency from a single-pulse sensor on PA0 with
TIM2 input capture and print the results over UART.

## 原理

PA0 is `GPIO_AF1_TIM2` alternate-function input. `HAL_TIM_IC_Init()`
sets TIM2 prescaler 15 and period 0xFFFFFFFF; `HAL_TIM_IC_ConfigChannel()`
sets channel 1 to rising-edge capture, prescaler DIV1, no filter.
`HAL_TIM_IC_Start_IT()` starts capture; `TIM2_IRQHandler()` calls
`HAL_TIM_IRQHandler()`, and `HAL_TIM_IC_CaptureCallback()` computes
`period = now - prev_capture` and prints `period=NNNNNNN freq=NNNN`
over USART2 (PA2/PA3, 115200 8N1). Frequency is `1000000 / period`
at the reset 16 MHz clock with prescaler 15. Independent rewrite;
reference meyubcan/stm32-input-capture-speed (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Pulse input | PA0 (TIM2 CH1) | Single-pulse sensor, no pull-up |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ready`, then one `period=NNNNNNN freq=NNNN`
line per rising edge on PA0.

## 构建

```sh
cmake -S examples/stm32f4/tim2-input-capture -B build/tim2-input-capture \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/tim2-input-capture
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify period/frequency
against a known pulse source.

## 状态

Build VERIFIED (Round 7). Hardware INCONCLUSIVE — single-pulse
sensor availability was not confirmed, and flashing/measurement were
not run.

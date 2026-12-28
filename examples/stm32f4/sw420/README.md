# sw420 — STM32F407 SW-420 vibration sensor

## 目的

Detect vibration or knock events from an SW-420 sensor via a GPIO
interrupt and report each trigger with a running count over UART.

## 原理

PA0 is a pull-up input wired to the SW-420 digital output. A
falling-edge EXTI interrupt on `EXTI_LINE_0` routes through
`EXTI0_IRQHandler` to `HAL_EXTI_IRQHandler`, and the registered
callback increments a counter and prints it over USART2 (PA2/PA3,
115200 8N1). The sensor output goes low while vibration is
detected, so falling edges mark each event. Independent rewrite;
reference the local STM32 tutorial archive Hardware/SW420
direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SW-420 digital output | PA0 | SW-420 module, pull-up input, falling-edge EXTI |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `sw420 ready`. Each vibration or knock
prints `sw420 trigger count=NNNNN` with an incrementing count.
No events print nothing beyond the ready line.

## 构建

```sh
cmake -S examples/stm32f4/sw420 -B build/sw420 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/sw420
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
SW-420 module wired to PA0 and knock or shake it to check trigger
counts.

## 状态

Build VERIFIED (Round 18). Hardware INCONCLUSIVE — SW-420 module
availability was not confirmed and flashing/triggering were not run.

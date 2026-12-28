# fan — STM32F407 fan PWM speed control

## 目的

Drive a fan with TIM2 PWM on PA0, stepping the duty cycle through
0, 25, 50, 75, and 100 percent, and report each duty over UART.

## 原理

PA0 is `GPIO_AF1_TIM2` channel 1. TIM2 runs at prescaler 83
(1 MHz) with period 49 (20 kHz PWM). The main loop steps the
duty in 25-percent increments every 500 ms and writes the compare
register with `__HAL_TIM_SET_COMPARE`, so the fan speed follows
the duty. Results print over USART2 (PA2/PA3, 115200 8N1).
Independent rewrite; reference the local STM32 tutorial archive
Hardware/fan direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| TIM2 channel 1 PWM (fan control) | PA0 | Fan module PWM input |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `fan ready`, then every 500 ms prints
`duty_pct=NNNNN` cycling 0, 25, 50, 75, 100, 0, ... The fan
should speed up and slow down in step with the printed duty.

## 构建

```sh
cmake -S examples/stm32f4/fan -B build/fan \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/fan
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
fan wired to PA0 and watch speed change with the printed duty.

## 状态

Build VERIFIED (Round 19). Hardware INCONCLUSIVE — fan availability
was not confirmed and flashing/speed control were not run.

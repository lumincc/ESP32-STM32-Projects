# pwm-duty — STM32F407 PWM duty output

## 目的

Output a 10 kHz PWM on PA0 and step the duty cycle through
0, 25, 50, 75, and 100 percent, reporting each duty over UART.
No external hardware is needed.

## 原理

PA0 is `GPIO_AF1_TIM2` channel 1. TIM2 runs at prescaler 83
(1 MHz) with period 99 (10 kHz PWM). The main loop steps the
duty in 25-percent increments every 500 ms and writes the
compare register with `__HAL_TIM_SET_COMPARE`. Results print
over USART2 (PA2/PA3, 115200 8N1). Independent rewrite;
reference the local STM32 tutorial archive Hardware direction
(F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| TIM2 channel 1 PWM | PA0 | No external device needed |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `pwm-duty ready`, then every 500 ms
prints `duty_pct=NNNNN` cycling 0, 25, 50, 75, 100, 0, ...

## 构建

```sh
cmake -S examples/stm32f4/pwm-duty -B build/pwm-duty \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/pwm-duty
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify the
duty sequence on USART2 and, if attached, a load on PA0.

## 状态

Build VERIFIED (Round 30). Hardware INCONCLUSIVE — on-board PWM
behavior was not flashed or observed.

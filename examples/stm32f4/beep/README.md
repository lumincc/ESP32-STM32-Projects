# beep — STM32F407 buzzer GPIO/timer driver

## 目的

Toggle a buzzer on PA5 every 500 ms, with a TIM2 PWM tone on PA1,
and report each toggle over UART.

## 原理

PA5 is a push-pull GPIO output switched by `HAL_GPIO_WritePin`
every 500 ms. PA1 is `GPIO_AF1_TIM2` channel 2 with a 5 kHz PWM
(prescaler 83, period 199, pulse 100) providing a continuous tone
reference. Status prints over USART2 (PA2/PA3, 115200 8N1).
Independent rewrite; reference the local STM32 tutorial archive
Hardware/Beep direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Buzzer GPIO | PA5 | Buzzer module input |
| TIM2 channel 2 PWM tone | PA1 | Buzzer module tone input |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `beep ready`, then alternates
`beep on` and `beep off` every 500 ms. The PA5 buzzer toggles
in step with the printed status; PA1 carries a steady 5 kHz PWM
tone.

## 构建

```sh
cmake -S examples/stm32f4/beep -B build/beep \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/beep
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
buzzer wired to PA5 (and optionally PA1) and listen for the
500 ms toggling.

## 状态

Build VERIFIED (Round 20). Hardware INCONCLUSIVE — buzzer
availability was not confirmed and flashing/sound were not run.

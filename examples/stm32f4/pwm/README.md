# pwm — STM32F407 TIM2 CH2 PA1

## 目的

Drive a PWM output on PA1 from TIM2 channel 2.

## 原理

PA1 is configured as `GPIO_AF1_TIM2` push-pull. `HAL_TIM_PWM_Init()`
sets TIM2 prescaler 15 and period 999; `HAL_TIM_PWM_ConfigChannel()`
sets channel 2 to PWM1, pulse 500, high polarity; `HAL_TIM_PWM_Start()`
starts the channel. At the reset clock this is about 50% duty. The
MSP enables the TIM2 and GPIOA clocks.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| PWM output | PA1 (TIM2 CH2) | No external device needed |

## 预期行为

After flashing, PA1 outputs a PWM waveform at about 50% duty. No serial
output.

## 构建

```sh
cmake -S examples/stm32f4/pwm -B build/pwm \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/pwm
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with an oscilloscope
or logic analyzer on PA1.

## 状态

Build VERIFIED (Round 3). Hardware PWM output INCONCLUSIVE — flashing
and measurement were not run.

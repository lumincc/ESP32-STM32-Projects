# blink — STM32F407 GPIO PA5

## 目的

Toggle the LED on PA5 every 500 ms to prove the HAL GPIO path works.

## 原理

`HAL_Init()` initializes the HAL and tick; `HAL_GPIO_Init()` configures
PA5 as push-pull output; the loop calls `HAL_GPIO_TogglePin()` then
`HAL_Delay(500)`. `stm32f4xx_hal_msp.c` enables the GPIOA clock.
Clock is left at the reset default (HSI).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| LED output | PA5 | No external device needed |

## 预期行为

After flashing, the LED toggles once every 500 ms (2 Hz). No serial
output.

## 构建

```sh
cmake -S examples/stm32f4/blink -B build/blink \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/blink
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify by watching the
LED toggle at 500 ms intervals.

## 状态

Build VERIFIED (Round 2). Hardware behavior INCONCLUSIVE — flashing and
observation were not run.

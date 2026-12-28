# adc — STM32F407 ADC1 CH4 PA4

## 目的

Read the analog voltage on PA4 and print raw and approximate millivolt
values over UART.

## 原理

PA4 is analog input. `HAL_ADC_Init()` sets ADC1 to 12-bit, right
aligned, single conversion, software trigger; `HAL_ADC_ConfigChannel()`
selects channel 4. The loop calls `HAL_ADC_Start()`,
`HAL_ADC_PollForConversion()`, and `HAL_ADC_GetValue()`, then prints a
zero-padded `adc=XXXX mv=XXXX` line over USART2 (PA2/PA3, 115200 8N1),
assuming a 3.3 V reference.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Analog input | PA4 (ADC1 CH4) | No external device needed; apply a voltage between 0 and 3.3 V |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ready`, then every 500 ms a line such as
`adc=2048 mv=1650` (values depend on the input voltage).

## 构建

```sh
cmake -S examples/stm32f4/adc -B build/adc \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/adc
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify by applying a known
voltage to PA4 and comparing the printed millivolt value.

## 状态

Build VERIFIED (Round 3). Hardware voltage reading INCONCLUSIVE —
flashing and measurement were not run.

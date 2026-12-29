# adc-filtered — STM32F407 ADC single-channel sampling with filtering

## 目的

Sample ADC1 channel 4 once per loop, average eight conversions,
and smooth the result with an exponential filter, printing raw
and filtered millivolts over UART.

## 原理

PA4 is an analog input on ADC1 channel 4. `HAL_ADC_Init()` sets
12-bit resolution, software trigger, single conversion, and 15-cycle
sampling. Eight conversions are averaged, converted to millivolts
with a 3.3 V reference, then smoothed by an exponential filter
(`filtered += (mv - filtered) / 4`). Results print over
USART2 (PA2/PA3, 115200 8N1). Independent rewrite; reference
the local STM32 tutorial archive Hardware/ADC direction (F103
bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| ADC1 channel 4 | PA4 | No external device needed |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

No external hardware is needed; the on-board ADC is used.

## 预期行为

After flashing, UART prints `adc-filtered ready`, then every
500 ms prints `adc=NNNNN`, `mv=NNNNN`, and `filtered_mv=NNNNN`.
The filtered value converges smoothly toward the raw value.

## 构建

```sh
cmake -S examples/stm32f4/adc-filtered -B build/adc-filtered \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/adc-filtered
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
checking that filtered_mv tracks mv smoothly on USART2.

## 状态

Build VERIFIED (Round 28). Hardware INCONCLUSIVE — on-board ADC
behavior was not flashed or observed.

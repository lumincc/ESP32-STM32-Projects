# water — STM32F407 water level sensor

## 目的

Sample a water-level sensor analog output with ADC1 and print
raw ADC, millivolts, and a heuristic level percentage over UART.

## 原理

PA4 is an analog input on ADC1 channel 4. `HAL_ADC_Init()` sets
12-bit resolution, software trigger, single conversion, and 15-cycle
sampling. Eight conversions are averaged, converted to millivolts
with a 3.3 V reference, and mapped heuristically from 3300 mV
(empty, 0%) to 500 mV (full, 100%) — the mapping is uncalibrated.
Results print over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite; reference the local STM32 tutorial archive
Hardware/water direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| ADC1 channel 4 (water level output) | PA4 | Water level sensor analog output |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `water ready`, then every 500 ms prints
`adc=NNNNN`, `mv=NNNNN`, and `level_pct=NNNNN`. Empty levels give
high millivolts and low percentage; full levels give low millivolts
and high percentage. Percentages require local calibration.

## 构建

```sh
cmake -S examples/stm32f4/water -B build/water \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/water
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
water level sensor wired to PA4, at empty and full levels, and
calibrate the voltage-to-percentage mapping locally.

## 状态

Build VERIFIED (Round 21). Hardware INCONCLUSIVE — water level
sensor availability was not confirmed and flashing/reading were
not run.

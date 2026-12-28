# ph — STM32F407 pH sensor

## 目的

Sample a pH probe analog output with ADC1 and print raw ADC,
millivolts, and a heuristic pH value over UART.

## 原理

PA4 is an analog input on ADC1 channel 4. `HAL_ADC_Init()` sets
12-bit resolution, software trigger, single conversion, and 15-cycle
sampling. Eight conversions are averaged, converted to millivolts
with a 3.3 V reference, and mapped heuristically: pH 7.0 at 1850
mV, pH 4.0 at 2750 mV, pH 10.0 at 950 mV — the mapping is
uncalibrated and must be calibrated locally before trusting readings.
Results print over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite; reference the local STM32 tutorial archive
Hardware/PH direction (F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| ADC1 channel 4 (pH probe output) | PA4 | pH probe module analog output |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ph ready`, then every 500 ms prints
`adc=NNNNN`, `mv=NNNNN`, and `ph_x100=NNNNN`. Values near 700
correspond to neutral pH under the heuristic mapping; calibration
buffers are required for accurate readings.

## 构建

```sh
cmake -S examples/stm32f4/ph -B build/ph \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ph
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
pH probe wired to PA4 and calibrate with pH 4.0, 7.0, and 10.0
buffers before trusting readings.

## 状态

Build VERIFIED (Round 18). Hardware INCONCLUSIVE — pH probe
availability was not confirmed and flashing/reading were not run.

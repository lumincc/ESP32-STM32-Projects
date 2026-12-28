# light-sensor — STM32F407 light sensor

## 目的

Sample a photoresistor light sensor divider output with ADC1 and
print raw ADC, millivolts, and a heuristic brightness percentage
over UART.

## 原理

PA4 is an analog input on ADC1 channel 4. `HAL_ADC_Init()` sets
12-bit resolution, software trigger, single conversion, and 15-cycle
sampling. Eight conversions are averaged, converted to millivolts
with a 3.3 V reference, and mapped heuristically from 3300 mV
(dark, 0%) to 500 mV (bright, 100%) — the mapping is uncalibrated.
Results print over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite; reference the local STM32 tutorial archive
Hardware/LightSensor direction (F103 bare-metal to F4 HAL porting
approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| ADC1 channel 4 (photoresistor divider) | PA4 | Light sensor module analog output |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `light-sensor ready`, then every 500 ms
prints `adc=NNNNN`, `mv=NNNNN`, and `bright_pct=NNNNN`. Bright
light gives low millivolts and high percentage; darkness gives
high millivolts and low percentage. Percentages require local
calibration.

## 构建

```sh
cmake -S examples/stm32f4/light-sensor -B build/light-sensor \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/light-sensor
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
light sensor wired to PA4, in darkness and bright light, and
calibrate the voltage-to-percentage mapping locally.

## 状态

Build VERIFIED (Round 22). Hardware INCONCLUSIVE — light sensor
availability was not confirmed and flashing/reading were not run.

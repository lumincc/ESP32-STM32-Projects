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

## 深度文档（Round 40）

### 原理与数据流

PA4 is an analog input on ADC1 channel 4 (12-bit, right
aligned, software trigger, 15-cycle sampling, clock
prescaler PCLK_DIV2), identical in structure to `yl69`.
Each poll takes 8 conversions with `HAL_ADC_Start` +
`HAL_ADC_PollForConversion` (10 ms timeout), averages
the successful ones, converts the mean to millivolts
with `value * 3300 / 4095`, then maps voltage to pH with
a single linear formula: `ph_x100 = 700 + (1850 - mv) *
300 / 900`, clamped to 0..1400. The formula places pH 7.0
at 1850 mV, pH 4.0 at 2750 mV, and pH 10.0 at 950 mV —
a heuristic slope of 300 pH_x100 units per 900 mV.
The loop prints `adc=`, `mv=`, and `ph_x100=` every
500 ms. The reading is uncalibrated; the comment in the
code says so explicitly.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| ADC1 IN4 | PA4 | analog | 12-bit, 15-cycle sampling |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | pH probe | analog out | 1850 mV = pH 7.0 (heuristic) |

### 关键参数与调优

- The linear map assumes a fixed probe slope (300/900
  pH_x100 per mV) and a fixed neutral point (1850 mV).
  Real probes drift and age; two-point calibration
  (pH 4.0 and pH 7.0 buffers) is required for real use.
- Clamps 0..1400 keep the output within pH 0.0-14.0;
  out-of-range voltages saturate instead of wrapping.
- 8-sample average with per-sample 10 ms poll timeout;
  failed conversions are skipped, and `count == 0`
  yields `value = 0`.
- Sampling time 15 cycles: pH electrodes are
  high-impedance; lengthen to 84 cycles if readings
  are unstable.
- Temperature compensation is absent — pH readings shift
  with temperature, so treat results as indicative only.

### 预期输出与故障排查

- Expected: `ph ready`, then `adc=`, `mv=`, `ph_x100=`
  every 500 ms (pH 7.0 shows as 700).
- `adc=` stuck at 4095 or 0: PA4 floating or the probe
  output shorted; check the probe wiring and supply.
- `ph_x100` pinned at 0 or 1400: voltage outside the
  heuristic range — the probe is uncalibrated or the
  supply is wrong.
- Readings drift between polls: 15-cycle sampling too
  short for the electrode impedance — lengthen the
  sampling time.
- pH 7.0 buffer does not read 700: the probe's neutral
  voltage is not 1850 mV — recalibrate the offset.
- No `ph ready`: board not flashed or USART2 not
  attached.

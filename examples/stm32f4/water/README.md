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

## 深度文档（Round 42）

### 原理与数据流

PA4 is an analog input on ADC1 channel 4 (12-bit, right
aligned, software trigger, 15-cycle sampling, clock
prescaler PCLK_DIV2). Each poll takes 8 conversions with
`HAL_ADC_Start` + `HAL_ADC_PollForConversion` (10 ms
timeout), averages only the successful ones, converts the
mean to millivolts with `value * 3300 / 4095`, and maps
the voltage linearly to a level percentage: 3300 mV is
0% (empty), 500 mV is 100% (full), and in between
`level_pct = (3300 - mv) * 100 / 2800`. The loop prints
`adc=`, `mv=`, and `level_pct=` every 500 ms. The sensor
is a resistive water-level probe whose resistance falls
as water rises — the same family as the YL69, with
different endpoint constants (500 mV full vs 600 mV for
moisture).

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| ADC1 IN4 | PA4 | analog | 12-bit, 15-cycle sampling |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | Water level probe | resistive | 3300 mV empty, 500 mV full |

### 关键参数与调优

- 8-sample average with per-sample 10 ms poll timeout;
  failed conversions are skipped, and `count == 0` yields
  `value = 0`. Increase the sample count for smoother
  readings at the cost of poll time.
- Sampling time 15 cycles: the ADC input impedance needs
  time to charge; longer sampling (e.g. 84 cycles) helps
  high-impedance probes.
- Heuristic endpoints 3300 mV (0%) and 500 mV (100%):
  re-measure with the probe dry and submerged and update
  both constants.
- The linear map is an approximation; probe resistance
  vs depth is not linear, and the probe corrodes when
  powered continuously — power-gate it in real use.
- ADC clock prescaler PCLK_DIV2 (21 MHz ADC clock from
  42 MHz APB2) stays within the 36 MHz ADC limit.

### 预期输出与故障排查

- Expected: `water ready`, then `adc=`, `mv=`,
  `level_pct=` every 500 ms.
- `adc=` stuck at 4095: PA4 floating or the probe output
  shorted to 3.3 V; check the probe wiring.
- `adc=` stuck at 0: probe output grounded or the ADC
  channel misconfigured.
- `level_pct` jumps wildly: 15-cycle sampling is too
  short for the probe impedance — lengthen the sampling
  time or add more averaging.
- Readings drift over days: probe corrosion from constant
  power — power-gate the probe and sample briefly.
- No `water ready`: board not flashed or USART2 not
  attached.

# yl69 — STM32F407 YL69 soil moisture sensor

## 目的

Sample the YL69 soil moisture sensor analog output with ADC1 and
print raw ADC, millivolts, and a heuristic moisture percentage
over UART.

## 原理

PA4 is an analog input on ADC1 channel 4. `HAL_ADC_Init()` sets
12-bit resolution, software trigger, single conversion, and 15-cycle
sampling. Eight conversions are averaged, converted to millivolts
with a 3.3 V reference, and mapped heuristically from 3300 mV
(dry, 0%) to 600 mV (wet, 100%) — the mapping is uncalibrated.
Results print over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite; reference the local STM32 tutorial archive
Hardware/YL69 direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| ADC1 channel 4 (YL69 AOUT) | PA4 | YL69 module analog output |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `yl69 ready`, then every 500 ms prints
`adc=NNNNN`, `mv=NNNNN`, and `moisture_pct=NNNNN`. Dry soil gives
high millivolts and low percentage; wet soil gives low millivolts
and high percentage. Percentages require local calibration.

## 构建

```sh
cmake -S examples/stm32f4/yl69 -B build/yl69 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/yl69
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
YL69 module wired to PA4, in dry and wet soil, and calibrate the
voltage-to-percentage mapping locally.

## 状态

Build VERIFIED (Round 17). Hardware INCONCLUSIVE — YL69 module
availability was not confirmed and flashing/reading were not run.

## 深度文档（Round 40）

### 原理与数据流

PA4 is an analog input on ADC1 channel 4 (12-bit, right
aligned, software trigger, 15-cycle sampling, clock
prescaler PCLK_DIV2). Each poll takes 8 conversions with
`HAL_ADC_Start` + `HAL_ADC_PollForConversion` (10 ms
timeout), averages only the successful ones, converts the
mean to millivolts with `value * 3300 / 4095`, and maps
the voltage linearly to a moisture percentage: 3300 mV
is 0% (dry), 600 mV is 100% (wet), and in between
`pct = (3300 - mv) * 100 / 2700`. The loop prints
`adc=`, `mv=`, and `moisture_pct=` every 500 ms. The
mapping is a heuristic for a resistive YL69 probe — the
probe's voltage is not linear in soil moisture, and the
sensor corrodes when powered continuously, so real
deployments should power-gate the probe.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| ADC1 IN4 | PA4 | analog | 12-bit, 15-cycle sampling |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | YL69 | resistive probe | 3300 mV dry, 600 mV wet |

### 关键参数与调优

- 8-sample average with per-sample 10 ms poll timeout;
  failed conversions are skipped, and `count == 0` yields
  `value = 0`. Increase the sample count for smoother
  readings at the cost of poll time.
- Sampling time 15 cycles: the ADC input impedance needs
  time to charge; longer sampling (e.g. 84 cycles) helps
  high-impedance probes like the YL69.
- Heuristic endpoints 3300 mV (0%) and 600 mV (100%):
  re-measure with the probe in air (dry) and in water
  (wet) and update both constants.
- The linear map is an approximation; real soil moisture
  curves are non-linear and temperature-dependent.
- ADC clock prescaler PCLK_DIV2 (21 MHz ADC clock from
  42 MHz APB2) stays within the 36 MHz ADC limit.

### 预期输出与故障排查

- Expected: `yl69 ready`, then `adc=`, `mv=`,
  `moisture_pct=` every 500 ms.
- `adc=` stuck at 4095: PA4 floating or the probe output
  shorted to 3.3 V; check the probe wiring.
- `adc=` stuck at 0: probe output grounded or the ADC
  channel misconfigured.
- `moisture_pct` jumps wildly: 15-cycle sampling is too
  short for the probe impedance — lengthen the sampling
  time or add more averaging.
- Readings drift over days: YL69 corrosion from constant
  power — power-gate the probe and sample briefly.
- No `yl69 ready`: board not flashed or USART2 not
  attached.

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

## 深度文档（Round 43）

### 原理与数据流

PA4 is an analog input on ADC1 channel 4 (12-bit, right
aligned, software trigger, 15-cycle sampling, clock
prescaler PCLK_DIV2). Each poll takes 8 conversions with
`HAL_ADC_Start` + `HAL_ADC_PollForConversion` (10 ms
timeout), averages only the successful ones, converts the
mean to millivolts with `value * 3300 / 4095`, and maps
the voltage linearly to a brightness percentage: 3300 mV
is 0% (dark), 500 mV is 100% (bright), and in between
`bright_pct = (3300 - mv) * 100 / 2800`. The loop prints
`adc=`, `mv=`, and `bright_pct=` every 500 ms. The sensor
is a photoresistor divider, so high voltage means dark
and low voltage means bright — the opposite of a direct
photodiode reading. The mapping is a heuristic, stated
as uncalibrated in the code.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| ADC1 IN4 | PA4 | analog | 12-bit, 15-cycle sampling |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | Photoresistor | voltage divider | 3300 mV dark, 500 mV bright |

### 关键参数与调优

- 8-sample average with per-sample 10 ms poll timeout;
  failed conversions are skipped, and `count == 0` yields
  `value = 0`. Increase the sample count for smoother
  readings at the cost of poll time.
- Sampling time 15 cycles: the ADC input impedance needs
  time to charge; longer sampling (e.g. 84 cycles) helps
  high-impedance divider circuits.
- Heuristic endpoints 3300 mV (0%) and 500 mV (100%):
  re-measure in darkness and bright light and update
  both constants.
- The linear map is an approximation; photoresistor
  resistance vs illuminance is exponential, so the
  percentage is indicative only.
- ADC clock prescaler PCLK_DIV2 (21 MHz ADC clock from
  42 MHz APB2) stays within the 36 MHz ADC limit.

### 预期输出与故障排查

- Expected: `light-sensor ready`, then `adc=`, `mv=`,
  `bright_pct=` every 500 ms.
- `adc=` stuck at 4095: PA4 floating or the divider top
  shorted to 3.3 V; check the resistor wiring.
- `adc=` stuck at 0: divider bottom grounded or the ADC
  channel misconfigured.
- `bright_pct` jumps wildly: 15-cycle sampling too short
  for the divider impedance — lengthen the sampling
  time or add more averaging.
- Brightness inverted vs expectation: the divider is
  wired with the photoresistor on the wrong side — swap
  the resistor and photoresistor positions.
- No `light-sensor ready`: board not flashed or USART2
  not attached.

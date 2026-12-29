# ds18b20 — STM32F407 OneWire temperature sensor

## 目的

Read temperature from a DS18B20 sensor over a single GPIO using
the OneWire bus protocol.

## 原理

PA0 is the OneWire data line (output push-pull with pull-up,
switched to input to sample bits). A reset pulse (low 500 us,
release, sample presence) starts each transaction. Skip ROM
(0xCC), Convert T (0x44), wait 1 s, then Skip ROM + Read
Scratchpad (0xBE) reads the two temperature bytes. The raw
value is 1/16 deg C; it is converted to 1/10 deg C and printed
over USART2 (PA2/PA3, 115200 8N1). Independent rewrite;
reference the local STM32 tutorial archive DS18B20 direction
(F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| OneWire data | PA0 | DS18B20 module, 4.7 k pull-up |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ds18b20 ready`, then every 2 s
prints `temp_x10=NNNNN` (signed), or `no device` when no sensor
responds to the reset pulse.

## 构建

```sh
cmake -S examples/stm32f4/ds18b20 -B build/ds18b20 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ds18b20
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with a DS18B20
module wired to PA0 with a 4.7 k pull-up and check plausible
temperature.

## 状态

Build VERIFIED (Round 15). Hardware INCONCLUSIVE — DS18B20
availability was not confirmed and flashing/reading were not run.

## 深度文档（Round 40）

### 原理与数据流

PA0 is the single 1-Wire data line: push-pull output with
pull-up for drive, switched to input for sampling. Delays
come from `ow_delay_us()`, which busy-waits on `HAL_GetTick`
for whole milliseconds and falls back to a `us * 84` NOP
loop for sub-millisecond slots. `ow_reset()` drives the line
low for 500 µs, releases it, switches to input after 70 µs,
and samples presence at 60 µs. Bit slots are 10/60 µs for
writes and 10/20/50 µs for reads. The main loop uses Skip
ROM (0xCC): reset, Convert T (0x44), wait 1 s, reset, Skip
ROM, Read Scratchpad (0xBE), then reads two bytes (low,
high) and converts the 1/16 °C raw value to 1/10 °C with
`(temp_x16 * 10) / 16`. A failed reset prints `no device`
and retries after 1 s; successful reads print
`temp_x10=` with a leading `-` for negative values. Only
the first two scratchpad bytes are read — no CRC check.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| 1-Wire data | PA0 | push-pull / input | pull-up, 1 sensor (Skip ROM) |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | DS18B20 | 1-Wire | Skip ROM 0xCC, Convert T 0x44, Read 0xBE |

### 关键参数与调优

- Reset pulse 500 µs, presence sample at 70+60 µs — the
  datasheet window; shortening either breaks presence
  detection.
- Write slot 10 µs low + 60 µs hold; read slot 10 µs low,
  sample at 20 µs, 50 µs recovery. The sub-ms NOP loop
  (`us * 84`) assumes 84 MHz; re-check if the clock changes.
- Conversion wait is a fixed 1 s `HAL_Delay` — enough for
  12-bit resolution (750 ms max). Polling the busy flag
  (scratchpad bit 4) is faster but not implemented.
- `ow_delay_us` mixes `HAL_GetTick` and NOP counting, so
  `us < 1000` is the only precise path; the tick branch is
  coarse.
- Single-sensor only: Skip ROM addresses all devices at
  once, so multiple sensors corrupt each other's data.

### 预期输出与故障排查

- Expected: `ds18b20 ready`, then `temp_x10=NNNNN` every
  2 s (negative values prefixed with `-`).
- `no device` repeatedly: sensor absent, PA0 not wired, or
  the presence window missed — check the pull-up and the
  500 µs reset pulse.
- `temp_x10=850` stuck: reading the power-on default
  (85.0 °C) — the conversion wait is too short or the
  sensor did not convert.
- Temperature jumps wildly: bit-slot timing off (clock
  change) or a second sensor sharing the bus via Skip ROM.
- No `ds18b20 ready`: board not flashed or USART2 not
  attached.

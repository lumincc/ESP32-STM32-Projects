# ds18b20-it — STM32F407 DS18B20 multi-sensor 1-Wire ROM search

## 目的

Enumerate every DS18B20 on a shared 1-Wire bus with a ROM
search, then read each sensor individually (MATCH ROM) on a
1-second TIM2 interrupt schedule. Distinct from `ds18b20`,
which uses Skip ROM and polls one sensor in a loop.

## 原理

PA0 is the single 1-Wire data line (push-pull with pull-up,
switched to input for sampling). `ow_reset()` issues the
500 µs reset pulse and samples the presence pulse;
`ow_write_bit`/`ow_read_bit` use 10/60 µs and 10/20/50 µs
slots, with delays from a busy-wait loop (42 cycles per
microsecond at 84 MHz). `ow_search()` runs the standard
Dallas/Maxim ROM traversal (SEARCH ROM 0xF0, 64 bits,
`last_discrepancy` tracking) and collects up to 4 ROM codes.
TIM2 (prescaler 83, period 999999) fires a 1-second
interrupt that sets `poll_pending`; the main loop then
converts and reads each ROM individually with MATCH ROM
(0x55), CONVERT T (0x44) and READ SCRATCHPAD (0xBE),
converting the 1/16 °C raw value to 1/10 °C. Independent
rewrite; no reference implementation was copied.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| 1-Wire data | PA0 | Up to 4 DS18B20 sensors |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ds18b20-it start`, one
`found rom=` line per sensor, `devices=NNNNN`, then
`ds18b20-it polling`. Every second it prints `dev=`,
`rom=` and `temp_x10=` for each discovered sensor. With no
sensor wired it prints `no device`.

## 构建

```sh
cmake -S examples/stm32f4/ds18b20-it -B build/ds18b20-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ds18b20-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with
one or more DS18B20 sensors on PA0 and check the `found rom=`
and `temp_x10=` lines on USART2 (PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 37). Hardware INCONCLUSIVE — DS18B20
availability was not confirmed and flashing/reading were
not run.

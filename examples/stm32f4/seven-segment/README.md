# seven-segment — STM32F407 seven-segment display

## 目的

Display digits 0–9 on a single common-cathode seven-segment
display via GPIO, cycling one digit per second, reporting each
digit over UART.

## 原理

Seven segment pins are push-pull GPIO outputs. A lookup table
maps each digit to a segment mask (bit 0=a, 1=b, 2=c, 3=d,
4=e, 5=f, 6=g); `show_digit()` writes each segment pin from
the mask. Common-cathode logic: a pin at high lights its
segment. Results print over USART2 (PA2/PA3, 115200 8N1).
Independent rewrite; reference
DanielRajChristeen/STM32-7-Segment-Display-HAL-Coding-Method
(MIT) — the common-cathode assumption must be confirmed on
the display hardware.

## 接线

| Segment | Default pin | Configurable |
| --- | --- | --- |
| a | PA0 | Seven-segment display, 220–330Ω resistor |
| b | PA1 | Seven-segment display, 220–330Ω resistor |
| c | PA4 | Seven-segment display, 220–330Ω resistor |
| d | PA5 | Seven-segment display, 220–330Ω resistor |
| e | PA6 | Seven-segment display, 220–330Ω resistor |
| f | PA7 | Seven-segment display, 220–330Ω resistor |
| g | PA8 | Seven-segment display, 220–330Ω resistor |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `seven-segment ready`, then every
second prints the current digit byte and the display shows
0, 1, 2, ... 9, 0, ...

## 构建

```sh
cmake -S examples/stm32f4/seven-segment -B build/seven-segment \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/seven-segment
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
common-cathode seven-segment display and 220–330Ω resistors wired
to PA0, PA1, PA4–PA8.

## 状态

Build VERIFIED (Round 25). Hardware INCONCLUSIVE — display and
resistor availability were not confirmed and flashing/display were
not run.

## 深度文档（Round 44）

### 原理与数据流

The display is a single common-cathode digit driven by
seven push-pull GPIO pins: a PA0, b PA1, c PA4, d PA5,
e PA6, f PA7, g PA8. `digit_segments[10]` maps each digit
to a segment bitmask (bit 0 = a, bit 1 = b, ..., bit 6 =
g) using the standard patterns (0 = 0x3F, 1 = 0x06,
2 = 0x5B, ..., 9 = 0x6F). `show_digit()` writes each pin
from the mask bits, and the main loop cycles digits
0-9 every second, printing `digit=NNNNN` (the ASCII digit
in a `d` + digit + newline buffer) over USART2. There is
no multiplexing, no decimal point, and no blanking — the
digit is static between updates. The segment pins avoid
PA2/PA3 (USART2) by using PA4-PA8 for c-g.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| Segment a | PA0 | push-pull | mask bit 0 |
| Segment b | PA1 | push-pull | mask bit 1 |
| Segment c | PA4 | push-pull | mask bit 2 |
| Segment d | PA5 | push-pull | mask bit 3 |
| Segment e | PA6 | push-pull | mask bit 4 |
| Segment f | PA7 | push-pull | mask bit 5 |
| Segment g | PA8 | push-pull | mask bit 6 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | 7-segment | common cathode | single digit |

### 关键参数与调优

- Common-cathode only: a high pin lights the segment.
  A common-anode display needs the mask inverted.
- The lookup table is the standard segment set; 2 uses
  0x5B (abged) and 6 uses 0x7D (afgced) — the classic
  patterns that read correctly at a glance.
- `show_digit` masks with `digit % 10`, so out-of-range
  values wrap instead of faulting.
- No current limiting: a bare digit draws about 20 mA
  per segment; add 220-330 ohm resistors in series with
  each segment for safe operation.
- The 1 s cycle is a demo counter; a multiplexed display
  would need a timer-driven scan, not `HAL_Delay`.

### 预期输出与故障排查

- Expected: `seven-segment ready`, then digits 0-9 on the
  display and `digit=NNNNN` every second.
- Wrong digit shape: segment pin mapping mismatched with
  the display's pinout — re-check a-g against the datasheet.
- Digit shows inverted segments: common-anode display
  wired as common-cathode — invert the mask logic.
- Display dim or flickering: segment resistors too large
  or the supply current limited.
- No `seven-segment ready`: board not flashed or USART2
  not attached.

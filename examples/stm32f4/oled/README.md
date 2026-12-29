# oled — STM32F407 OLED display

## 目的

Initialize an SSD1306-class OLED over I2C1, clear the screen,
and draw a full border frame, reporting readiness over UART.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 400 kHz, 7-bit addressing. The display at 7-bit address
0x3C is initialized with a command sequence (display off,
page addressing, 64 rows, charge pump, display on), then cleared
with 1024 zero bytes and a border drawn pixel by pixel via page
and column commands. Status prints over USART2 (PA2/PA3, 115200
8N1). Independent rewrite; reference the local STM32 tutorial
archive lesson 02 (OLED+IIC) and Hardware/OLED direction
(F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | OLED module, 7-bit address 0x3C |
| I2C1 SDA | PA7 | OLED module, 7-bit address 0x3C |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `oled ready`, then the display shows
a rectangular border. If the display is absent it prints
`no device` and halts.

## 构建

```sh
cmake -S examples/stm32f4/oled -B build/oled \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/oled
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
OLED module wired to PA6/PA7 and check the border frame.

## 状态

Build VERIFIED (Round 23). Hardware INCONCLUSIVE — OLED module
availability was not confirmed and flashing/rendering were not run.

## 深度文档（Round 43）

### 原理与数据流

The SSD1306 is driven over I2C1 (PA6/PA7, 400 kHz, 7-bit
address 0x3C passed as `0x3CU << 1`). `oled_write()`
prepends a control byte (0x00 for commands, 0x40 for
data) and sends the whole buffer with one
`HAL_I2C_Master_Transmit` (100 ms timeout). `oled_init()`
sends the standard SSD1306 sequence: display off (0xAE),
horizontal addressing mode (0x20/0x00), start line 0x40,
page 0xB0, multiplex 63 (0xA8/0x3F), segment remap 0xA1,
COM scan reverse 0xC8, COM pins 0xDA/0x12, charge pump
on (0x8D/0x04), normal display (0xA6), contrast 0x81
(without a contrast value byte — the display uses its
default), then display on 0xAF twice. `oled_clear()`
writes 1024 zero bytes to page 0, and `oled_draw_border()`
sets the four edges pixel by pixel with `oled_draw_pixel()`,
which repositions to the page/column and writes one
masked byte. The firmware halts forever on a failed
`HAL_I2C_IsDeviceReady` check.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| I2C1 SCL | PA6 | `GPIO_AF4_I2C1` | pull-up, 400 kHz |
| I2C1 SDA | PA7 | `GPIO_AF4_I2C1` | pull-up, 7-bit address 0x3C |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | SSD1306 | I2C OLED | 128x64, page addressing |

### 关键参数与调优

- Bus speed 400 kHz is the SSD1306 maximum; the 100 ms
  timeout covers the 1024-byte clear comfortably.
- `oled_write` builds a stack buffer of 1025 bytes for
  the clear — large for the stack but safe at this call
  depth. Smaller data writes use 2-byte buffers.
- The init sequence sends 0x81 (set contrast) without a
  following contrast byte; the display keeps its
  previous contrast. Add a byte (e.g. 0x7F) for a
  defined contrast.
- `oled_draw_border` issues 384 individual pixel writes
  (each three commands plus a data byte) — slow but
  simple; batching by page would be much faster.
- `HAL_I2C_IsDeviceReady` failure halts the loop forever;
  the display is assumed present at boot.

### 预期输出与故障排查

- Expected: `oled ready`, then a border frame on the
  128x64 display.
- `no device` and silence: SDA/SCL swapped, pull-ups
  missing, or wrong address (0x3D for some modules).
- Display stays blank: init order wrong or the charge
  pump (0x8D/0x04) skipped — the display needs the
  pump on.
- Border shifted or mirrored: segment remap (0xA1) or
  COM scan (0xC8) mismatched with the module's wiring.
- Border drawn but offset by one page: page address
  (0xB0 | page) computed from the wrong y coordinate.
- No `oled ready`: board not flashed or USART2 not
  attached.

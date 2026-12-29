# lis3dsh-spi — STM32F407 LIS3DSH over SPI1

## 目的

Read the LIS3DSH 3-axis accelerometer over SPI1, print raw axis
values over UART, and drive PA5 from the Z-axis sign.

## 原理

PA7/PA6/PA5 are `GPIO_AF5_SPI1` alternate-function pins; PE3 is a
push-pull software CS. `HAL_SPI_Init()` sets SPI1 master, 8-bit,
CPOL low, CPHA 1-edge, prescaler 16, MSB first, software NSS.
Single-byte register reads set the read bit (0x80) in the address
byte; writes use the plain address byte. The code reads WHO_AM_I
(0x0F, expected 0x7D), writes CTRL_REG1 (0x1E) = 0x50, then reads
X/Y/Z low/high registers (0x08-0x0D) and prints magnitudes over
USART2 (PA2/PA3, 115200 8N1). Independent rewrite; reference
atillab1/stm32f407-custom-drivers 011_SPI_LIS3DSH (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 MOSI | PA7 | On-board LIS3DSH (F4DISCOVERY) |
| SPI1 MISO | PA6 | On-board LIS3DSH (F4DISCOVERY) |
| SPI1 SCK | PA5 | On-board LIS3DSH (F4DISCOVERY) |
| CS | PE3 | On-board LIS3DSH (F4DISCOVERY) |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `lis3dsh start`, then `whoami=0x7D`
(expected), then an `x=NNNN y=NNNN z=NNNN` line. PA5 is set when
the Z-axis raw value is positive.

## 构建

```sh
cmake -S examples/stm32f4/lis3dsh-spi -B build/lis3dsh-spi \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/lis3dsh-spi
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify `whoami=0x7D`
and axis values changing with board orientation.

## 状态

Build VERIFIED (Round 6). Hardware INCONCLUSIVE — F4DISCOVERY
on-board LIS3DSH availability was not confirmed and flashing/reading
were not run.

## 深度文档

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| SPI1 MOSI | PA7 | `GPIO_AF5_SPI1` | F4DISCOVERY LIS3DSH |
| SPI1 MISO | PA6 | `GPIO_AF5_SPI1` | F4DISCOVERY LIS3DSH |
| SPI1 SCK | PA5 | `GPIO_AF5_SPI1` | F4DISCOVERY LIS3DSH |
| CS | PE3 | push-pull | software CS |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |

### 关键参数与调优

- SPI1: master, 8-bit, CPOL low, CPHA 1-edge, prescaler 16, MSB first, software NSS.
- WHO_AM_I 0x0F expected 0x7D; CTRL_REG1 0x1E = 0x50; axis registers 0x08-0x0D.
- Read bit 0x80 set in address byte for reads.

### 故障排查

- `whoami` not 0x7D: board has no LIS3DSH, CS not driven, or SPI polarity wrong.
- Axis values stuck: CTRL_REG1 not written or chip in power-down.
- PA5 not changing: Z-axis sign check requires a fresh read.

## 深度文档（Round 33）

### 原理与数据流

The LIS3DSH is read over SPI1 with a software chip select on
PE3. Every register access is a two-byte frame: first the
address byte (read bit 0x80 set for reads, plain address for
writes), then the data byte. The sequence is: read WHO_AM_I
(0x0F, expected 0x7D) as a bus/device sanity check; write
CTRL_REG1 (0x1E) = 0x50 to enable the X/Y/Z axes at 25 Hz with
normal measurement mode; then read the six axis registers
(0x08-0x0D, low/high pairs). Axis magnitudes are printed over
USART2, and PA5 is driven from the sign of the Z raw value.
SPI is configured as master, 8-bit, CPOL low, CPHA 1-edge,
prescaler 16 (about 5.25 MHz), MSB first, software NSS, so
PE3 must be asserted around every frame manually.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| SPI1 MOSI | PA7 | `GPIO_AF5_SPI1` | F4DISCOVERY LIS3DSH |
| SPI1 MISO | PA6 | `GPIO_AF5_SPI1` | F4DISCOVERY LIS3DSH |
| SPI1 SCK | PA5 | `GPIO_AF5_SPI1` | F4DISCOVERY LIS3DSH |
| CS | PE3 | push-pull | software CS, idle high |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | LIS3DSH | SPI | WHO_AM_I 0x0F, CTRL_REG1 0x1E, axes 0x08-0x0D |

### 关键参数与调优

- Prescaler 16 (~5.25 MHz): safe for the on-board sensor;
  do not raise until WHO_AM_I reads cleanly at the current rate.
- CTRL_REG1 = 0x50: axes enabled, 25 Hz ODR, normal mode.
  Change the ODR only via the CTRL_REG1 ODR field (bits 7-5).
- CS must be low for the whole two-byte frame and high between
  frames; dropping CS mid-frame corrupts the read.
- PA5 reflects the Z sign from the latest read only; static
  reads will not change it.
- For continuous sampling, poll the axis registers at a rate
  below the configured ODR — out of scope for this one-shot
  build.

### 预期输出与故障排查

- Expected: `lis3dsh start`, `whoami=0x7D`, then an
  `x=NNNN y=NNNN z=NNNN` line; PA5 set when Z is positive.
- `whoami` not 0x7D: wrong board (no LIS3DSH), CS not driven,
  or CPOL/CPHA wrong — re-check the SPI init and PE3.
- Axis values stuck at zero: CTRL_REG1 not written or chip in
  power-down; confirm the write frame completed before reads.
- Axis values noisy: prescaler too fast for the wiring or CS
  glitches; drop to prescaler 32 and re-test.
- PA5 never changes: Z read stale or sign test on the wrong
  byte — confirm the low/high byte assembly.

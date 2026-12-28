# bmp388 — STM32F407 I2C3

## 目的

Probe a BMP388 pressure sensor over I2C3 and print its chip ID and raw
pressure/temperature data over UART.

## 原理

PA8/PB4 are `GPIO_AF4_I2C3` pull-up pins. `HAL_I2C_Init()` sets I2C3
to 100 kHz, 7-bit addressing. `HAL_I2C_Mem_Read`/`HAL_I2C_Mem_Write`
access the BMP388 at 7-bit address 0x76: read chip ID at register
0x00, write operating mode 0x13 to register 0x1C, then read 6 raw
bytes at register 0x04. Results print over USART2 (PA2/PA3, 115200
8N1). Independent rewrite; reference kasmozcn/bmp388_stm32f401 (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C3 SCL | PA8 | BMP388 module, 7-bit address 0x76 |
| I2C3 SDA | PB4 | BMP388 module, 7-bit address 0x76 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `bmp388 start`, then `chip_id=0x` plus the
read value (expected 0x10 for BMP388) and `raw ok` or `raw fail`.
If no device responds it prints `no device`.

## 构建

```sh
cmake -S examples/stm32f4/bmp388 -B build/bmp388 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/bmp388
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with a BMP388
module wired to PA8/PB4 and check `chip_id=0x10`.

## 状态

Build VERIFIED (Round 6). Hardware INCONCLUSIVE — BMP388 availability
was not confirmed and flashing/reading were not run.

## 深度文档

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| I2C3 SCL | PA8 | `GPIO_AF4_I2C3` | pull-up |
| I2C3 SDA | PB4 | `GPIO_AF4_I2C3` | pull-up |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |

### 关键参数与调优

- I2C3: 100 kHz, 7-bit addressing, duty cycle 2.
- BMP388: 7-bit address 0x76; chip ID register 0x00 (expected 0x10); operating mode 0x13 written to 0x1C; raw data 6 bytes at 0x04.
- Timeout: 100 ms per `HAL_I2C_Mem_*` call.

### 故障排查

- `no device`: I2C3 pins not wired, module absent, or address mismatch.
- `chip_id` not 0x10: wrong module or bus fault.
- `raw fail`: register write rejected; check 0x1C write status.

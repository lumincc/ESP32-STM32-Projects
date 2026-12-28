# w5500-modbus — STM32F407 W5500 Modbus TCP/RTU gateway

## 目的

Wire a W5500 SPI Ethernet chip and a Modbus RTU link, probe the
W5500 version register, and send Modbus RTU read-holding frames
from USART2.

## 原理

SPI1 (PA5 SCK, PA6 MISO, PA7 MOSI, `GPIO_AF5_SPI1`) uses
CPOL=1, CPHA=1, software CS PA8, and reset PA0. The version
register (SPI command 0x00, address 0x00) is read once and
printed on the debug UART. USART2 (PA2/PA3) runs at 9600 8N2
for Modbus RTU; PA4 toggles the RS-485 DE/RE direction, and
frames use CRC16 (polynomial 0xA001). The TCP 502 server side
is represented by the SPI probe; full socket programming is
out of scope for this skeleton. Independent rewrite; reference
wangquan66699/stm32f407-modbus-gateway (MIT) — pins were
rechecked against this board's UART and SPI assignments.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 SCK | PA5 | W5500 SPI |
| SPI1 MISO | PA6 | W5500 SPI |
| SPI1 MOSI | PA7 | W5500 SPI |
| W5500 CS | PA8 | Software CS |
| W5500 RESET | PA0 | Reset pulse |
| RS-485 DE/RE | PA4 | MAX3485 direction |
| USART2 TX/RX (RTU) | PA2/PA3 | Modbus RTU, 9600 8N2 |
| USART1 TX/RX (debug) | PA9/PA10 | Debug, 115200 8N1 |

## 预期行为

After flashing, debug UART prints `w5500-modbus ready`, then
`ver=0xXX`. Each second it prints `rtu ok` or `rtu fail`
depending on whether a 9-byte RTU response arrived.

## 构建

```sh
cmake -S examples/stm32f4/w5500-modbus -B build/w5500-modbus \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/w5500-modbus
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
W5500 SPI Ethernet module and a MAX3485 RS-485 module wired as
above, checking `ver=0xXX` and `rtu ok`.

## 状态

Build VERIFIED (Round 27). Hardware INCONCLUSIVE — W5500 and
MAX3485 module availability were not confirmed and flashing/
socket traffic were not run.

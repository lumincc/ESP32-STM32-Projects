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

## 深度文档（Round 44）

### 原理与数据流

Three peripherals run together. SPI1 (PA5 SCK, PA6 MISO,
PA7 MOSI, `GPIO_AF5_SPI1`) talks to the W5500 with CPOL
1 / CPHA 1 (SPI_PHASE_2EDGE), prescaler 2 (42 MHz),
software CS on PA8, and a reset pulse on PA0 at init.
`spi_transfer()` asserts CS around each
`HAL_SPI_TransmitReceive` call. At startup the firmware
reads the W5500 version register (command 0x00, address
0x00) and prints `ver=0x` plus the third byte. USART2
(PA2/PA3, 9600 8N2) is the Modbus RTU side with DE/RE
on PA4: every second it builds an 8-byte frame
(slave 1, function 3, start 0, count 2), computes the
CRC16 (poly 0xA001, init 0xFFFF) with `crc16_modbus()`,
drives DE high, transmits, drives DE low, and waits
500 ms for a 9-byte response, printing `rtu ok` or
`rtu fail`. USART1 (PA9/PA10, 115200) is the debug
console. The TCP 502 server side is represented by the
SPI probe only — no FreeRTOS and no socket code.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| SPI1 MOSI | PA7 | `GPIO_AF5_SPI1` | W5500 data |
| SPI1 MISO | PA6 | `GPIO_AF5_SPI1` | W5500 data |
| SPI1 SCK | PA5 | `GPIO_AF5_SPI1` | CPOL=1, CPHA=1, prescaler 2 |
| W5500 CS | PA8 | push-pull | software CS |
| W5500 RESET | PA0 | push-pull | 1 ms low pulse at init |
| RS-485 DE/RE | PA4 | push-pull | high = transmit |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | Modbus RTU, 9600 8N2 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | Modbus RTU, 9600 8N2 |
| USART1 TX | PA9 | `GPIO_AF7_USART1` | debug, 115200 |
| USART1 RX | PA10 | `GPIO_AF7_USART1` | debug, 115200 |
| Device | W5500 | SPI Ethernet | version register 0x00 |

### 关键参数与调优

- SPI polarity: CPOL 1 / CPHA 1 is the W5500's required
  mode; using 1-edge sampling reads the wrong phase and
  the version register returns garbage.
- Prescaler 2 (42 MHz) is the fastest setting; drop to
  prescaler 4 if transfers are intermittent on long
  wires.
- The version register read uses command byte 0x00 and
  two address bytes, with the data byte in `rx[2]`;
  `ver=0x04` is the expected value for a W5500.
- Modbus frame: slave 1, function 3 (read holding
  registers), start address 0, count 2, CRC low byte
  first. The 9-byte response expects 2 data bytes plus
  address/function/byte-count/CRC.
- DE/RE is driven high only during `HAL_UART_Transmit`,
  then low for the receive window — a half-duplex
  transceiver requires this sequencing.
- The 500 ms receive timeout and 1 s poll interval are
  generous for a local RS-485 bus.

### 预期输出与故障排查

- Expected: `w5500-modbus ready`, `ver=0x04`, then
  `rtu ok` or `rtu fail` every second.
- `ver=` not 0x04: CPOL/CPHA wrong, CS not driven, or
  the W5500 absent — re-check PA8 and the SPI mode.
- `rtu fail` always: RS-485 not wired, DE/RE stuck, or
  the slave does not answer — check PA4 sequencing.
- `rtu ok` but wrong data: the response is not parsed —
  the code only checks the receive status, not the CRC
  or contents.
- No `w5500-modbus ready`: board not flashed or USART1
  (debug) not attached.

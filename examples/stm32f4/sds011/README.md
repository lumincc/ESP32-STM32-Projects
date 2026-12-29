# sds011 — STM32F407 SDS011 laser dust sensor

## 目的

Receive SDS011 PM2.5 / PM10 data frames over USART1 using
interrupt-driven receive, validate the frame checksum, and
print the concentrations as 0.1 µg/m³ units.

## 原理

PA9/PA10 are `GPIO_AF7_USART1` at 9600 8N1. The sensor
streams 10-byte data frames autonomously (about once per
second in query mode or continuously in reporting mode):

```
AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB
```

`HAL_UART_Receive_IT` arms a one-byte receive; the
`USART1_IRQHandler`/`HAL_UART_RxCpltCallback` pair collects
bytes into a 10-byte frame buffer, resynchronizing on the
0xAA header byte. `process_frame()` checks the header
(0xAA/0xC0), the trailer (0xEB), and the checksum (sum of
bytes 1-6, stored at byte 7), then decodes the
little-endian PM2.5 (bytes 2-3) and PM10 (bytes 4-5)
values in 0.1 µg/m³ units. Invalid frames print
`bad frame`. Independent rewrite; no reference
implementation was copied.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX | PA9 | SDS011 RX |
| USART1 RX | PA10 | SDS011 TX |

## 预期行为

After flashing, UART prints `sds011 ready`, then per frame
`pm25_x10=NNNNN` and `pm10_x10=NNNNN` (divide by 10 for
µg/m³), or `bad frame` for corrupt frames.

## 构建

```sh
cmake -S examples/stm32f4/sds011 -B build/sds011 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/sds011
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
SDS011 module on PA9/PA10 (9600 8N1) and check the PM readings.

## 状态

Build VERIFIED (Round 41). Hardware INCONCLUSIVE — SDS011
availability was not confirmed and flashing/reading were
not run.

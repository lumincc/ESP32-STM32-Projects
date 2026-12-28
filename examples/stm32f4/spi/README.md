# spi — STM32F407 SPI1 self-test

## 目的

Run an SPI1 transmit/receive self-test with no attached device and print
the HAL status and first received byte over UART.

## 原理

PA7/PA6/PA5 are `GPIO_AF5_SPI1` alternate-function push-pull pins;
PA4 is a push-pull CS output. `HAL_SPI_Init()` sets SPI1 master, 8-bit,
CPOL low, CPHA 1-edge, prescaler 16, MSB first, hardware NSS. The
self-test transmits `DE AD BE EF` with `HAL_SPI_TransmitReceive()` and
prints the status and first received byte over USART2 (PA2/PA3,
115200 8N1).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 MOSI | PA7 | No external device needed |
| SPI1 MISO | PA6 | No external device needed |
| SPI1 SCK | PA5 | No external device needed |
| CS | PA4 | No external device needed |

## 预期行为

After flashing, UART prints `self-test`, then a line such as
`status=0x00 rx=0xFF` (received byte is bus state with no device),
then `done`.

## 构建

```sh
cmake -S examples/stm32f4/spi -B build/spi \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/spi
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify by attaching an
SPI device and checking the received bytes match the transmitted data.

## 状态

Build VERIFIED (Round 4). Hardware self-test INCONCLUSIVE — no device
was attached and flashing was not run.

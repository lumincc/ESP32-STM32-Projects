# spi-it — STM32F407 SPI transfer with interrupt

## 目的

Run an SPI1 transmit/receive transfer with `HAL_SPI_TransmitReceive_IT`
and report the first received byte over UART, using no external
hardware.

## 原理

SPI1 (PA7 MOSI, PA6 MISO, PA5 SCK, `GPIO_AF5_SPI1`) runs
CPOL=0, CPHA=1, prescaler 16, software CS PA4. The transfer
starts with `HAL_SPI_TransmitReceive_IT`; `SPI1_IRQHandler`
routes to `HAL_SPI_IRQHandler`, and `HAL_SPI_TxRxCpltCallback`
sets a completion flag the main loop waits on. Results print
over USART2 (PA2/PA3, 115200 8N1). Independent rewrite;
reference the local STM32 tutorial archive Hardware direction
(F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 MOSI | PA7 | No external device needed |
| SPI1 MISO | PA6 | No external device needed |
| SPI1 SCK | PA5 | No external device needed |
| SPI1 CS (software) | PA4 | No external device needed |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `spi-it ready`, then `rx0=0xXX`
and `done`. The received byte depends on the bus idle state
when no slave is attached.

## 构建

```sh
cmake -S examples/stm32f4/spi-it -B build/spi-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/spi-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify that
`rx0` prints after the interrupt completes.

## 状态

Build VERIFIED (Round 29). Hardware INCONCLUSIVE — on-board SPI
behavior was not flashed or observed.

# spi-dma — STM32F407 SPI1 DMA transmit/receive

## 目的

Transmit and receive 4 bytes over SPI1 using DMA (TX DMA2
Stream3, RX DMA2 Stream4) and report the first received byte
over UART. Distinct from `spi` (blocking self-test) and
`spi-it` (interrupt-driven `HAL_SPI_TransmitReceive_IT`).

## 原理

PA7/PA6/PA5 are `GPIO_AF5_SPI1` (MOSI/MISO/SCK); PA4 is a
push-pull software CS. `HAL_SPI_MspInit` initializes DMA2
Stream3 (channel 3, memory-to-peripheral) and DMA2 Stream4
(channel 3, peripheral-to-memory) and links them as
`hspi->hdmatx`/`hspi->hdmarx`. `HAL_SPI_TransmitReceive_DMA`
moves `DE AD BE EF` out and captures the received bytes;
`HAL_SPI_TxRxCpltCallback` sets `spi_done`. CS is asserted
around the transfer and released after completion. Results
print over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite of the local Hardware direction, ported from
bare-metal F103 thinking to F4 HAL. No external hardware is
needed.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 MOSI | PA7 | No external device needed |
| SPI1 MISO | PA6 | No external device needed |
| SPI1 SCK | PA5 | No external device needed |
| CS | PA4 | Software CS |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `spi-dma start`, then `rx[0]=0x`
plus the first received byte, then `spi-dma done`.

## 构建

```sh
cmake -S examples/stm32f4/spi-dma -B build/spi-dma \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/spi-dma
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify the
received byte on USART2 (PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 34). Hardware INCONCLUSIVE — on-board SPI
availability was not confirmed and flashing was not run.

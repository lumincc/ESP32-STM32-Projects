# usart-dma — STM32F407 USART1 DMA transmit/receive

## 目的

Send a banner and capture a 16-byte receive buffer over
USART1 using DMA (TX DMA2 Stream7, RX DMA2 Stream5), then
report the first two received bytes. No external hardware
is needed — the on-board UART suffices.

## 原理

PA9/PA10 are `GPIO_AF7_USART1` at 115200 8N1. `HAL_UART_MspInit`
initializes DMA2 Stream7 (channel 4, memory-to-peripheral) as
`uart->hdmatx` and DMA2 Stream5 (channel 4, peripheral-to-memory)
as `uart->hdmarx`. `HAL_UART_Transmit_DMA` sends the banner;
`HAL_UART_TxCpltCallback` sets `tx_done`. `HAL_UART_Receive_DMA`
arms a 16-byte buffer; `HAL_UART_RxCpltCallback` sets
`rx_done`, and the first two bytes are printed as hex. DMA
interrupts route through `DMA2_Stream7_IRQHandler` and
`DMA2_Stream5_IRQHandler` into `HAL_DMA_IRQHandler`. Independent
rewrite; no reference implementation was copied.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX | PA9 | DMA2 Stream7, channel 4 |
| USART1 RX | PA10 | DMA2 Stream5, channel 4 |

## 预期行为

After flashing, UART prints `usart-dma ready`, then `rx arm`.
Send 16 bytes on the same port; the firmware then prints
`rx[0]=0x`, `rx[1]=0x` and `usart-dma done`.

## 构建

```sh
cmake -S examples/stm32f4/usart-dma -B build/usart-dma \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/usart-dma
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
sending 16 bytes on USART1 (PA9/PA10, 115200 8N1) and observing
the `rx[0]`/`rx[1]` report.

## 状态

Build VERIFIED (Round 35). Hardware INCONCLUSIVE — on-board UART
availability was not confirmed and flashing was not run.

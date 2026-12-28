# rndis — STM32F407 USB host demo

## 目的

Host-side USB demonstration: plug in a USB device and report
connect/disconnect events on UART. This is the HAL HCD host layer
of an RNDIS/CDC-ECM style demo; packet-level NDIS/PPP handling
is outside this build.

## 原理

USB_OTG_FS (PA11/PA12, `GPIO_AF10_OTG_FS`, embedded PHY) is driven
through HAL HCD (`HAL_HCD_Init`, `HAL_HCD_Start`,
`HAL_HCD_IRQHandler`). `HAL_HCD_ConnectCallback` and
`HAL_HCD_DisconnectCallback` set flags reported over USART2
(PA2/PA3, 115200 8N1). No FreeRTOS is used: the host layer is
polling/interrupt driven. Independent rewrite; reference
nicokorn/STM32F4XX_RNDIS_DEMO (MIT), which builds on the lrndis
upstream (RNDIS/CDC-ECM packet handling) — that packet layer is
not included here.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USB DM | PA11 | USB device |
| USB DP | PA12 | USB device |
| VBUS sense | PA9 | No external device needed |
| ID | PA10 | No external device needed |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `rndis host ready`, then `host connected`
or `host disconnected` as a USB device is plugged in or removed.

## 构建

```sh
cmake -S examples/stm32f4/rndis -B build/rndis \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/rndis
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify by plugging in
a USB device and checking the UART messages.

## 状态

Build VERIFIED (Round 12). Hardware INCONCLUSIVE — BlackPill board
availability was not confirmed and flashing/USB enumeration were not run.

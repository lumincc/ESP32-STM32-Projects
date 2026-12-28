# hid-keyboard — STM32F407 USB HID keyboard

## 目的

Present the STM32F407 as a full-speed USB HID Boot keyboard. A press of the
on-board PA0 button sends a preset key sequence over USB.

## 原理

USB_OTG_FS (PA11/PA12, GPIO_AF10_OTG_FS, embedded PHY, 8-byte EP0) is driven
directly through HAL PCD (`HAL_PCD_Init`, `HAL_PCD_Start`, `HAL_PCD_IRQHandler`).
Descriptors are implemented in `main.c`: device, configuration, HID, and a
68-byte keyboard report descriptor. Control transfers are handled in
`HAL_PCD_SetupStageCallback`; IN data is chunked in 8-byte EP0 packets via
`HAL_PCD_DataInStageCallback`. `SET_CONFIGURATION` opens interrupt endpoint
0x81 (8 bytes). PA0 (pull-up, EXTI falling) triggers a sequence of key
press/release reports (h, i, space, space, enter). Independent rewrite;
reference 8Altair/HID-keyboard (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USB DM | PA11 | No external device needed |
| USB DP | PA12 | No external device needed |
| VBUS sense | PA9 | No external device needed |
| ID | PA10 | No external device needed |
| Button | PA0 | On-board button |

## 预期行为

After flashing and connecting USB, the host enumerates a HID keyboard.
Pressing PA0 types `hi` followed by two spaces and Enter. Key presses are
sent as interrupt reports on EP1.

## 构建

```sh
cmake -S examples/stm32f4/hid-keyboard -B build/hid-keyboard \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/hid-keyboard
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify by enumerating the
device on the host and pressing PA0.

## 状态

Build VERIFIED (Round 8). Hardware INCONCLUSIVE — F411 board availability
was not confirmed and flashing/enumeration were not run.

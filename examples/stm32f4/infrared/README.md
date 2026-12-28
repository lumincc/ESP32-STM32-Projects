# infrared — STM32F407 infrared receiver

## 目的

Capture infrared remote pulses on PA0 with a both-edge GPIO
interrupt and report frame pulse counts and decoded bit patterns
over UART.

## 原理

PA0 is a pull-up input wired to an infrared receiver module. A
both-edge EXTI interrupt on `EXTI_LINE_0` routes through
`EXTI0_IRQHandler` to `HAL_EXTI_IRQHandler`; the callback
measures inter-edge deltas with `HAL_GetTick()`. Edges separated
by at least 20 ms start a new frame count; shorter edges shift a
bit into the pattern. After 32 pulses, `ir frame pulses` and
`ir bits` print over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite; reference the local STM32 tutorial archive
Hardware/Infrared direction (F103 bare-metal to F4 HAL porting
approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| IR receiver output | PA0 | IR receiver module, pull-up input, both-edge EXTI |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `infrared ready`. Pointing a remote
at the receiver prints `ir frame pulses=NNNNNN` and
`ir bits=NNNNNN` once per 32 pulses. Without a remote, nothing
beyond the ready line prints.

## 构建

```sh
cmake -S examples/stm32f4/infrared -B build/infrared \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/infrared
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
infrared receiver wired to PA0 and a remote, and check frame
reports on USART2.

## 状态

Build VERIFIED (Round 21). Hardware INCONCLUSIVE — IR receiver
availability was not confirmed and flashing/decoding were not run.

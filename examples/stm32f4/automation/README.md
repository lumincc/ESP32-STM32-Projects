# automation — STM32F407 automation control demo

## 目的

Demonstrate a GPIO/timer state machine: TIM2 interrupts drive
PA5/PA1/PA0 through ON and OFF phases, with the state reported
over UART. No external hardware is needed.

## 原理

TIM2 runs at prescaler 83 (1 MHz) with period 9999 (~10 ms).
`HAL_TIM_PeriodElapsedCallback` counts ticks and switches output
pins every 100 ticks (~1 second): ON phase sets PA5 and PA1 and
clears PA0; OFF phase clears PA5 and PA1 and sets PA0. The main
loop prints the current `state=ON` or `state=OFF` over USART2
(PA2/PA3, 115200 8N1). Independent rewrite; reference the local
STM32 tutorial archive Hardware/Automation direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Output 1 | PA5 | No external device needed |
| Output 2 | PA1 | No external device needed |
| Output 3 | PA0 | No external device needed |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `automation ready`, then alternates
`state=ON` and `state=OFF` every second, with PA5/PA1 high in
ON and PA0 high in OFF.

## 构建

```sh
cmake -S examples/stm32f4/automation -B build/automation \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/automation
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
checking PA0/PA1/PA5 transitions and the alternating state lines
on USART2.

## 状态

Build VERIFIED (Round 23). Hardware INCONCLUSIVE — on-board GPIO
behavior was not flashed or observed.

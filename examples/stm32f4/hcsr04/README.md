# hcsr04 — STM32F407 HC-SR04 ultrasonic ranging

## 目的

Measure distance with an HC-SR04 ultrasonic module using timer
input capture on the echo pin.

## 原理

PA1 is the trigger output (push-pull); PA0 is the echo input
(`GPIO_AF1_TIM2`) with `TIM_ICPOLARITY_BOTHEDGE` on channel 1.
`HAL_TIM_IC_CaptureCallback` records rising and falling edges;
the pulse width is converted with distance = duration * 343 / 2000
mm. A 10 ms trigger pulse starts each measurement. Results print
over USART2 (PA2/PA3, 115200 8N1). Independent rewrite;
reference the local STM32 tutorial archive Hardware/HCSR04
direction (F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Trigger | PA1 | HC-SR04 module |
| Echo | PA0 | HC-SR04 module |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `hcsr04 ready`, then every 500 ms
prints `dist_mm=NNNNN`, or `no echo` when no echo pulse arrives.

## 构建

```sh
cmake -S examples/stm32f4/hcsr04 -B build/hcsr04 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/hcsr04
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with an HC-SR04
module wired to PA0/PA1 and check plausible distances.

## 状态

Build VERIFIED (Round 16). Hardware INCONCLUSIVE — HC-SR04
availability was not confirmed and flashing/measurements were not run.

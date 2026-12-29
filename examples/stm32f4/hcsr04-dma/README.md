# hcsr04-dma — STM32F407 HC-SR04 DMA-buffered ranging

## 目的

Measure HC-SR04 distance with TIM2 both-edge input capture,
buffer pulse durations in a DMA-managed ring buffer, and
report the average of 8 samples. Distinct from `hcsr04`,
which prints each single measurement immediately.

## 原理

PA1 is the trigger (10 ms high pulse) and PA0 is the echo
input on TIM2 CH1 (`GPIO_AF1_TIM2`, both-edge input capture,
prescaler 83 = 1 MHz tick, 32-bit period). `HAL_TIM_IC_
CaptureCallback` records rising/falling counter values;
the pulse width is `falling - rising` microseconds. Each
duration is moved into `sample_buffer[8]` through DMA1
Stream2 (channel 5, peripheral-to-memory, circular, word
alignment) via `store_sample()`, which programs the stream
registers directly. When the ring wraps, the firmware
averages the 8 durations and prints `avg_mm=` (duration
times 343/2000) and `avg_us=`. Measurements repeat every
200 ms. Results print over USART2 (PA2/PA3, 115200 8N1).
Independent rewrite; no reference implementation was
copied.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| HC-SR04 Trig | PA1 | Trigger output |
| HC-SR04 Echo | PA0 | TIM2 CH1 input capture |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `hcsr04-dma ready`, then every
8 successful echoes prints `avg_mm=NNNNNN` and
`avg_us=NNNNNN`. A missing echo prints `no echo`.

## 构建

```sh
cmake -S examples/stm32f4/hcsr04-dma -B build/hcsr04-dma \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/hcsr04-dma
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
HC-SR04 module on PA1/PA0 and check the averaged readings on
USART2 (PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 38). Hardware INCONCLUSIVE — HC-SR04
availability was not confirmed and flashing/reading were
not run.

# dht22 — STM32F407 TIM2 input capture

## 目的

Read humidity and temperature from a DHT22 sensor on one GPIO using
timer input capture on both edges.

## 原理

PA0 is `GPIO_AF1_TIM2` with pull-up. `HAL_TIM_IC_Init()` sets TIM2
prescaler 83 (1 MHz), period 0xFFFFFFFF, and `TIM_ICPOLARITY_BOTHEDGE`
on channel 1. `HAL_TIM_IC_CaptureCallback` stores 40 edge deltas;
deltas above 40 ticks decode as bit 1. A 18 ms low start pulse then
release decodes 40 bits into 5 bytes (humidity, temperature, checksum).
Results print over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite; reference MohammadSoroushRabiei/STM32-DHT22-Driver (MIT).
DMA is not required: the capture buffer is filled by interrupt.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| DHT22 data | PA0 | One GPIO per sensor |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `dht22 ready`, then every 2 s prints
`humidity=NNNNN` and `temp_x10=NNNNN` (signed), or `checksum fail` /
`timeout` on bad frames.

## 构建

```sh
cmake -S examples/stm32f4/dht22 -B build/dht22 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/dht22
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with a DHT22
module wired to PA0 and check plausible humidity/temperature.

## 状态

Build VERIFIED (Round 11). Hardware INCONCLUSIVE — DHT22 availability
was not confirmed and flashing/reading were not run.

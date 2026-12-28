# ds18b20 — STM32F407 OneWire temperature sensor

## 目的

Read temperature from a DS18B20 sensor over a single GPIO using
the OneWire bus protocol.

## 原理

PA0 is the OneWire data line (output push-pull with pull-up,
switched to input to sample bits). A reset pulse (low 500 us,
release, sample presence) starts each transaction. Skip ROM
(0xCC), Convert T (0x44), wait 1 s, then Skip ROM + Read
Scratchpad (0xBE) reads the two temperature bytes. The raw
value is 1/16 deg C; it is converted to 1/10 deg C and printed
over USART2 (PA2/PA3, 115200 8N1). Independent rewrite;
reference the local STM32 tutorial archive DS18B20 direction
(F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| OneWire data | PA0 | DS18B20 module, 4.7 k pull-up |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ds18b20 ready`, then every 2 s
prints `temp_x10=NNNNN` (signed), or `no device` when no sensor
responds to the reset pulse.

## 构建

```sh
cmake -S examples/stm32f4/ds18b20 -B build/ds18b20 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ds18b20
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with a DS18B20
module wired to PA0 with a 4.7 k pull-up and check plausible
temperature.

## 状态

Build VERIFIED (Round 15). Hardware INCONCLUSIVE — DS18B20
availability was not confirmed and flashing/reading were not run.

# ina219 — STM32F407 INA219 current/voltage monitor

## 目的

Read shunt voltage, bus voltage, and power from an INA219 over I2C1
and print the readings over UART.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 100 kHz, 7-bit addressing. The INA219 at 7-bit address
0x48 is configured (register 0x00 = 0x3997), then shunt (0x01),
bus (0x02), and power (0x03) registers are read with
`HAL_I2C_Mem_Read()` and printed over USART2 (PA2/PA3, 115200 8N1).
Shunt values are signed; bus values are shifted by 1 LSB (2 mV).
Independent rewrite; reference the local STM32 tutorial archive
Hardware direction (F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | INA219 module, 7-bit address 0x48 |
| I2C1 SDA | PA7 | INA219 module, 7-bit address 0x48 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ina219 ready`, then every 500 ms prints
`shunt_mv=NNNNN`, `bus_mv=NNNNN`, and `power=NNNNN`. If the sensor
is absent it prints `no device` and halts. Read failures print
`read fail` and retry.

## 构建

```sh
cmake -S examples/stm32f4/ina219 -B build/ina219 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ina219
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
INA219 module wired to PA6/PA7 and check plausible shunt/bus/power
values under a known load.

## 状态

Build VERIFIED (Round 17). Hardware INCONCLUSIVE — INA219 module
availability was not confirmed and flashing/reading were not run.

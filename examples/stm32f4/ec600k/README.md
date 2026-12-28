# ec600k — STM32F407 LTE gateway

## 目的

Drive an EC600K 4G LTE module over USART1 and collect temperature/
humidity from an XY-MD02 sensor over USART2 RS485. Temperature/
humidity collection is the main path; 4G attach is optional.

## 原理

PA9/PA10 are `GPIO_AF7_USART1` at 115200 8N1 for EC600K AT
commands: `AT`, `AT+CGATT=1`, and `AT+CGDCONT=1,"IP","CMNET"`.
PA2/PA3 are `GPIO_AF7_USART2` at 9600 8N1 for the XY-MD02
RS485 Modbus-style query (unit 0x01, function 0x03, registers
0x0000-0x0001). Responses are parsed as big-endian humidity and
temperature values and printed over USART2. No FreeRTOS is used:
both UARTs are polled. Independent rewrite; reference
mjmokhtar/STM32F407VETx-EC600K-IoT (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX | PA9 | EC600K module |
| USART1 RX | PA10 | EC600K module |
| USART2 TX | PA2 | XY-MD02 RS485 |
| USART2 RX | PA3 | XY-MD02 RS485 |

## 预期行为

After flashing, UART prints `ec600k ready`, the first AT response,
then every 2 s prints `humidity=NNNNN` and `temp=NNNNN`, or
`xy fail` when the sensor does not answer.

## 构建

```sh
cmake -S examples/stm32f4/ec600k -B build/ec600k \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ec600k
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with an EC600K
module (with SIM) on PA9/PA10 and an XY-MD02 on PA2/PA3.

## 状态

Build VERIFIED (Round 12). Hardware INCONCLUSIVE — EC600K module and
SIM availability were not confirmed and flashing/AT/RS485 traffic
were not run.

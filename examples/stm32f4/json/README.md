# json — STM32F407 JSON parse/generate over USART

## 目的

Read a JSON line over USART2, extract the `"temp"` integer
value, and reply with a generated JSON object.

## 原理

USART2 (PA2/PA3, `GPIO_AF7_USART2`, 115200 8N1) reads lines
byte by byte with `HAL_UART_Receive`. A minimal parser scans
for the `"temp"` key, then parses the integer after the colon
with sign handling. The reply is generated as
`{"temp":NNNNN}` with zero-padded digits. No external
hardware is needed. Independent rewrite; reference the local
STM32 tutorial archive Hardware/JSON direction (F103
bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `json ready` and a prompt. Sending
`{"temp":25}` followed by Enter prints `{"temp":00025}`.
Lines without the key print `no temp key`; missing colons
print `parse fail`.

## 构建

```sh
cmake -S examples/stm32f4/json -B build/json \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/json
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
sending a JSON line on USART2 and checking the generated reply.

## 状态

Build VERIFIED (Round 26). Hardware INCONCLUSIVE — serial
behavior was not flashed or observed.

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

## 深度文档（Round 44）

### 原理与数据流

USART2 (PA2/PA3, 115200 8N1) runs a line-based JSON
micro-parser. `read_line()` collects bytes with a 100 ms
per-byte timeout until `\n` or the 64-byte buffer limit.
The main loop searches for the literal `"temp"` with
`strstr`, then finds the next `:` with `strchr`, then
`parse_int()` skips non-digit characters (handling an
optional `-`) and accumulates the integer value. The
reply is `{"temp":NNNNN}` printed zero-padded to 5
digits, with `}` and a newline appended. A missing key
prints `no temp key`; a missing colon prints `parse
fail`. The parser is deliberately minimal: it finds the
first `"temp"` occurrence anywhere in the line, ignores
nesting, arrays, strings, and floats, and truncates
values to 16 bits.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | None | serial JSON | 64-byte line buffer |

### 关键参数与调优

- Line buffer 64 bytes: longer input is truncated at 63
  characters plus the terminator, and the rest is lost.
- `parse_int` returns `uint16_t`, so values above 65535
  wrap and negative values print as large unsigned
  numbers (the reply uses `print_u16`, not a signed
  print).
- The reply format `{"temp":NNNNN}` always zero-pads to
  5 digits — values below 10000 print with leading zeros.
- `read_line` returns 0 on timeout with no data, and the
  main loop waits 100 ms before retrying, so idle input
  costs about 200 ms per cycle.
- No validation of JSON syntax: a line like `temp:25`
  (without quotes) still matches, because `strstr` looks
  for `"temp"` only — unquoted keys print `no temp key`.

### 预期输出与故障排查

- Expected: `json ready`, the prompt, then
  `{"temp":NNNNN}` per input line containing `"temp":`.
- `no temp key`: the line lacks the quoted `"temp"` key —
  check the input format.
- `parse fail`: `"temp"` found but no `:` after it.
- Reply shows a wrapped value: input above 65535 — the
  parser is 16-bit by design.
- No reply at all: line not terminated with `\n` — the
  buffer waits for the newline.
- No `json ready`: board not flashed or USART2 not
  attached.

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

## 深度文档（Round 42）

### 原理与数据流

PA0 is a pull-up input wired to an IR receiver module's
output, configured as EXTI line 0 with
`EXTI_TRIGGER_RISING_FALLING`. The callback measures the
inter-edge delta with `HAL_GetTick()`: a delta of 20 ms
or more counts as a pulse boundary (`pulse_count++`),
while a shorter delta shifts a 1 bit into `bits`. After
32 pulses the firmware prints `ir frame pulses=NNNNNN`
and `ir bits=NNNNNN` and resets both counters. The main
loop only idles — all decoding happens in the interrupt.
This is a heuristic frame counter, not a protocol
decoder: it does not distinguish NEC, RC5, or other
modulations, and `bits` only records short intervals as
ones.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| IR receiver OUT | PA0 | input, pull-up | EXTI line 0, both edges |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | IR receiver | 38 kHz demodulated | both-edge EXTI |

### 关键参数与调优

- Threshold 20 ms separates pulse boundaries from data
  bits. NEC frames use 562 µs/1.6875 ms spacings, so the
  20 ms threshold only catches the leader gap — the
  `bits` counter records every short edge as a 1.
- Frame length is fixed at 32 pulses; a NEC frame has
  67 pulses (leader + 32 bits), so this prints twice per
  NEC transmission with the second half mis-counted.
- `HAL_GetTick()` has 1 ms resolution — sub-millisecond
  IR timings are invisible to this decoder. Use a timer
  input capture for real protocol decoding.
- The callback prints from interrupt context with a
  blocking `HAL_UART_Transmit`; long prints delay the
  next edge capture.
- No debounce: receiver noise produces spurious edges.

### 预期输出与故障排查

- Expected: `infrared ready`, then per 32 pulses
  `ir frame pulses=NNNNNN` and `ir bits=NNNNNN`.
- No prints at all: receiver not powered, PA0 not wired,
  or the remote is not transmitting.
- `ir bits` always 0: every delta is >= 20 ms — the
  receiver output is idle-high and only the leader gap
  registers.
- Counts jump randomly: ambient IR noise (sunlight, LED
  flicker) triggers false edges — shield the receiver.
- No `infrared ready`: board not flashed or USART2 not
  attached.

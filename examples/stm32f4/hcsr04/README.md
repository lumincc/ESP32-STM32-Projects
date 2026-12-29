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

## 深度文档（Round 40）

### 原理与数据流

PA1 is the trigger (push-pull output) and PA0 is the echo
input on TIM2 CH1 (`GPIO_AF1_TIM2`, both-edge input capture,
prescaler 83 = 1 MHz tick, 32-bit period 0xFFFFFFFF). The
main loop pulses PA1 high for 10 ms via `HAL_Delay`, then
waits up to 500 ms (`50 x 10 ms`) for `pulse_done`. The
capture callback records the counter on each edge and sets
`pulse_done` on the falling edge; the pulse width is
`falling - rising` microseconds, converted with
`duration_us * 343 / 2000` to millimetres. Each cycle
prints `dist_mm=NNNNN` or `no echo`, then waits 500 ms.
The counter is free-running and never reset, so a stale
rising capture from a previous cycle cannot occur because
`trigger_pulse()` clears both captures. The 32-bit period
gives about 71 minutes of counter range at 1 MHz — wrap
is not a practical concern.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| HC-SR04 Trig | PA1 | push-pull | 10 ms high pulse |
| HC-SR04 Echo | PA0 | `GPIO_AF1_TIM2` | TIM2 CH1 both-edge capture |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | HC-SR04 | ultrasonic | 1 MHz counter, 32-bit period |

### 关键参数与调优

- Trigger pulse is 10 ms (`HAL_Delay(10)`) — longer than
  the datasheet's 10 µs minimum; harmless but wasteful.
  Shortening it requires a timer-based pulse.
- Prescaler 83 gives a 1 µs tick; the 343 m/s speed of
  sound is baked into `duration_us * 343 / 2000`.
- Echo timeout is 50 polls of 10 ms (500 ms); a target
  beyond about 85 m never returns — the practical range
  is the module's 4 m, so the timeout is generous.
- `ICFilter = 0`: no glitch filtering on the capture input;
  noisy wiring can produce false edges.
- The falling-edge check `falling > rising` guards against
  a missed rising edge; a stale capture prints `no echo`.

### 预期输出与故障排查

- Expected: `hcsr04 ready`, then `dist_mm=NNNNN` per
  measurement, or `no echo` when the target is missing.
- `no echo` always: Trig/Echo swapped, PA1 pulse not
  reaching the module, or no target in range.
- Distance stuck or doubling: a missed rising edge (the
  `falling > rising` guard rejects it) or double echoes
  from a reflective surface.
- Values jitter by tens of mm: 1 µs tick quantization is
  about 0.17 mm, so jitter comes from the module, not the
  counter — average multiple readings.
- No `hcsr04 ready`: board not flashed or USART2 not
  attached.

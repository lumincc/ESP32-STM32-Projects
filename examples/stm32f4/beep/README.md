# beep — STM32F407 buzzer GPIO/timer driver

## 目的

Toggle a buzzer on PA5 every 500 ms, with a TIM2 PWM tone on PA1,
and report each toggle over UART.

## 原理

PA5 is a push-pull GPIO output switched by `HAL_GPIO_WritePin`
every 500 ms. PA1 is `GPIO_AF1_TIM2` channel 2 with a 5 kHz PWM
(prescaler 83, period 199, pulse 100) providing a continuous tone
reference. Status prints over USART2 (PA2/PA3, 115200 8N1).
Independent rewrite; reference the local STM32 tutorial archive
Hardware/Beep direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Buzzer GPIO | PA5 | Buzzer module input |
| TIM2 channel 2 PWM tone | PA1 | Buzzer module tone input |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `beep ready`, then alternates
`beep on` and `beep off` every 500 ms. The PA5 buzzer toggles
in step with the printed status; PA1 carries a steady 5 kHz PWM
tone.

## 构建

```sh
cmake -S examples/stm32f4/beep -B build/beep \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/beep
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
buzzer wired to PA5 (and optionally PA1) and listen for the
500 ms toggling.

## 状态

Build VERIFIED (Round 20). Hardware INCONCLUSIVE — buzzer
availability was not confirmed and flashing/sound were not run.

## 深度文档（Round 42）

### 原理与数据流

Two independent outputs drive the buzzer. PA5 is a plain
push-pull GPIO toggled every 500 ms by the main loop
(`beep on` / `beep off` prints bracket each half-period).
PA1 is a 5 kHz PWM output (TIM2 CH2, `GPIO_AF1_TIM2`,
prescaler 83 = 1 MHz tick, period 199 = 5 kHz, PWM1,
pulse 100 = about 50% duty) that runs continuously once
started — it is not gated by the GPIO toggle. The
intended use is a passive buzzer on PA1 (tone) plus a
GPIO indicator on PA5, but the code drives both
simultaneously, so the buzzer sounds while PA5 is high
and the PWM keeps running while PA5 is low. The PWM
starts before the first `beep on` print, so the tone
begins at boot.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| Buzzer GPIO | PA5 | push-pull | 500 ms toggle |
| Buzzer PWM | PA1 | `GPIO_AF1_TIM2` | TIM2 CH2, 5 kHz, 50% duty |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | Buzzer | passive/active | 5 kHz tone |

### 关键参数与调优

- PWM period 199 at 1 MHz = 5 kHz; pulse 100 gives about
  50% duty. Change the period for a different tone, but
  keep pulse < period or the output locks high.
- The 500 ms GPIO toggle is independent of the PWM — the
  tone does not stop when PA5 goes low. Gate the PWM
  channel (or the duty) if a silent half-period is wanted.
- A passive buzzer needs the PWM; an active buzzer only
  needs the GPIO. Wiring both to one buzzer conflicts.
- The buzzer needs a transistor stage for larger modules;
  PA1/PA5 alone drive small 3.3 V buzzers only.
- `HAL_Delay(500)` pacing is coarse; the on/off timing
  is 500 ms ± UART print time.

### 预期输出与故障排查

- Expected: `beep ready`, then `beep on` / `beep off`
  every 500 ms, with a continuous 5 kHz tone on PA1.
- No tone: passive buzzer wired to PA5 instead of PA1,
  or the PWM channel not started.
- Tone never stops: expected — the PWM runs continuously;
  gate the channel if on/off tone is required.
- Beep timing irregular: UART prints add latency to the
  500 ms delays; use a timer for precise timing.
- No `beep ready`: board not flashed or USART2 not
  attached.

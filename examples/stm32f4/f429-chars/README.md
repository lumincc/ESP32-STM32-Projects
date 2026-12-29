# f429-chars

## Purpose

Run a plain-C floating-point GRU over fixed 30-point handwriting trajectories on an STM32F429 (Cortex-M4), classify each trajectory into one of 26 letters with a dense head, and print the prediction, confidence, and latency over USART2.

## Principle

The data shape is fixed before any logic: a trajectory is `static const int16_t trajectory[30][2]`, each point in milli-units of the unit square in the range -1000..1000. Each point is normalized to a float in [-1, 1] by dividing by 1000.0f before it enters the GRU. The GRU state is `float hidden[100]`, zero-initialized for every run. The output is `float scores[26]`; the prediction is the argmax and confidence is the top score minus the second-best score, the same convention as `f429-mnist`.

The forward pass is standard GRU in plain C, input dimension 2, hidden dimension 100, 30 timesteps, then a dense head from 100 to 26:

```text
z = sigmoid(Wz*x + Uz*h + bz)
r = sigmoid(Wr*x + Ur*h + br)
n = tanh(Wn*x + Un*(r*h) + bn)
h = (1-z)*n + z*h
```

The candidate `n` is computed for all hidden units before any `h` is updated, because `n` reads the previous `h`. `gru_sigmoid` and `gru_tanh` use `approx_exp`, a range-reduced polynomial exponential. `expf` does not link in this toolchain: it is undefined without `-lm`, and with `-lm` the math library pulls in libc code that requires `_close`, which the copied `syscalls.c` does not provide. The approximation clamps its argument to [-20, 20] and reduces by powers of two, so the gates saturate instead of overflowing. No `-lm` is linked.

Weights are deterministic synthetic values, not trained parameters. `init_weights` seeds a xorshift32 PRNG with `0x12345678U` and fills each matrix in a fixed order with `(rng % 2001U) - 1000`, divided by 1000.0f, scaled by a per-matrix factor (0.1f for input, bias, and dense matrices, 0.05f for recurrent matrices). Accuracy on real handwriting is unmeasured. This instance is a from-scratch rewrite inspired by the upstream project `dizcza/stm32f429-chars` (MIT); no upstream code, models, or weights were copied.

This instance is a downgrade from the upstream design. There is no X-CUBE-AI runtime, no trained model, and no Discovery touchscreen input. Input is two hand-authored demo trajectories compiled into the firmware: an "A-like" stroke pattern (left stroke up, right stroke down, then a crossbar) and a "B-like" pattern (vertical spine, then two bumps). The clock is left at the `HAL_Init` default because `f429-mnist` defines no `SystemClock_Config` either. USART2 runs at 115200 baud, 8N1, on PA2 (TX) and PA3 (RX) in alternate function AF7, with blocking `HAL_UART_Transmit`. Latency is measured with `HAL_GetTick()` around `run_gru` only. Output uses manual string and float printing with no `printf` or `snprintf`.

## Wiring

No external devices are required. The Discovery touchscreen is not used.

| Signal | Pin | Notes |
| --- | --- | --- |
| USART2 TX | PA2 | AF7_USART2, 115200 8N1 |
| USART2 RX | PA3 | AF7_USART2, 115200 8N1 |
| Ground | GND | Common ground with the serial adapter |

## Expected Behavior

After reset the firmware prints `f429-chars start` once, then repeats every second, once for each demo trajectory:

```text
pattern=A-like
predicted='A' (index 0) confidence=0.1234
latency_ms=<value>
pattern=B-like
predicted='B' (index 1) confidence=0.1234
latency_ms=<value>
```

The letter and confidence shown here are placeholders for the format. With synthetic weights the predicted letter is a deterministic function of the generated weights and the trajectory; it is not evidence of handwriting recognition accuracy. `latency_ms` is the `HAL_GetTick()` difference in milliseconds around the GRU forward pass and dense head only.

## Build

```sh
cmake -S examples/stm32f4/f429-chars -B build/f429-chars -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4" && cmake --build build/f429-chars
```

The build produces `build/f429-chars/f429-chars.elf`. The linker script is `examples/stm32f4/cmake/stm32f429.ld` (FLASH 2 MiB at 0x08000000, RAM 256 KiB at 0x20000000). HAL sources are `hal`, `hal_gpio`, `hal_rcc`, `hal_cortex`, `hal_pwr`, `hal_uart`, and `hal_dma` (the shared `stm32f4xx_hal_conf.h` enables DMA and `hal_uart` references `HAL_DMA_*`). No CMSIS-NN or X-CUBE-AI sources are linked.

## Flash and Verify

Flashing is performed by the operator with their own probe; no flash step was run for this instance. After flashing, open a serial monitor at 115200 8N1 on the USART2 pins and confirm the startup line followed by repeating `pattern=A-like` and `pattern=B-like` blocks, each with a `predicted='X' (index N) confidence=<value>` line and a `latency_ms=<value>` line.

## Status

Build: VERIFIED in this session (clean cmake configure and build, exit 0, zero warnings; `run_gru`, `gru_sigmoid`, `gru_tanh`, and `approx_exp` present in the ELF symbol table). Hardware verification was not run: status is hardware INCONCLUSIVE. Accuracy on real handwriting data is unmeasured because the weights are synthetic.

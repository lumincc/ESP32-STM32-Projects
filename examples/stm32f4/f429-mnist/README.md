# f429-mnist

## Purpose

Run an INT8 MNIST-format digit inference pipeline on an STM32F429 (Cortex-M4): a 3x3 convolution with 4 filters, 2x2 max pooling, and a 676-to-10 dense layer over procedurally generated 28x28 test patterns, printing the predicted digit, confidence, and latency over USART2.

## Principle

The pipeline uses the CMSIS-NN `arm_convolve_s8` kernel for the convolution and plain C for pooling and the dense layer. Tensors use HWC layout. The input is a uint8 grayscale image converted to centered int8 (`pixel - 128`) so the convolution uses zero input and output offsets. The convolution uses stride 1, no padding, dilation 1, and a ReLU clamp of 0 to 127, producing a 26x26x4 int8 output. The 2x2 max pool reduces that to 13x13x4 (676 values). The dense layer accumulates int8 inputs and weights into int32 scores with int32 biases. The predicted digit is the argmax score and confidence is the top score minus the second-best score.

This instance is a downgrade from the originally planned TFLM INT8 plus CMSIS-NN design. No TFLM runtime and no trained MNIST model are present in the local SDK, so the firmware contains no TFLM code and no trained weights. All weights and biases are deterministic synthetic values generated at startup from a fixed xorshift32 seed (`0x12345678`), documented as demo weights rather than trained parameters. Accuracy on real MNIST data is unmeasured. USART2 runs at 115200 baud, 8N1, on PA2 (TX) and PA3 (RX) in alternate function AF7. Latency is measured with `HAL_GetTick()` around the inference call only. Output uses manual string and integer printing with no `printf` or `snprintf`.

## Wiring

No external devices are required.

| Signal | Pin | Notes |
| --- | --- | --- |
| USART2 TX | PA2 | AF7_USART2, 115200 8N1 |
| USART2 RX | PA3 | AF7_USART2, 115200 8N1 |
| Ground | GND | Common ground with the serial adapter |

## Expected Behavior

After reset the firmware prints `f429-mnist start` once, then repeats every second:

```text
pattern=5 predicted=<digit> confidence=<value> latency_ms=<value>
pattern=blank predicted=<digit> confidence=<value> latency_ms=<value>
```

The two patterns are generated in code: a stroke-based digit "5" and a blank image. With synthetic weights the predicted digit is a deterministic function of the generated weights and the pattern; it is not evidence of digit recognition accuracy. Latency is the `HAL_GetTick()` difference in milliseconds around convolution, pooling, and the dense layer.

## Build

```sh
cmake -S examples/stm32f4/f429-mnist -B build/f429-mnist -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4" && cmake --build build/f429-mnist
```

The build produces `build/f429-mnist/f429-mnist.elf`. The linker script is `examples/stm32f4/cmake/stm32f429.ld` (FLASH 2 MiB at 0x08000000, RAM 256 KiB at 0x20000000).

## Flash and Verify

Flashing is performed by the operator with their own probe; no flash step was run for this instance. After flashing, open a serial monitor at 115200 8N1 on the USART2 pins and confirm the startup line followed by repeating `pattern=5` and `pattern=blank` lines with numeric `predicted`, `confidence`, and `latency_ms` fields.

## Status

Build: VERIFIED in this session (cmake configure and build exit 0, zero warnings; `arm_convolve_s8` present in the ELF symbol table). Hardware verification was not run: status is hardware INCONCLUSIVE. Accuracy on real MNIST data is unmeasured because the weights are synthetic.

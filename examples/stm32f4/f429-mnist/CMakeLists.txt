cmake_minimum_required(VERSION 3.20)
project(f429-mnist C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT DEFINED STM32_HAL_PATH)
  message(FATAL_ERROR "STM32_HAL_PATH is not set. Point it at a STM32CubeF4 checkout.")
endif()

set(STM32F4_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../cmake)

add_executable(f429-mnist
  main.c
  stm32f4xx_hal_msp.c
  syscalls.c
  ${STM32_HAL_PATH}/Drivers/CMSIS/Device/ST/STM32F4xx/Source/Templates/gcc/startup_stm32f429xx.s
  ${STM32_HAL_PATH}/Drivers/CMSIS/Device/ST/STM32F4xx/Source/Templates/system_stm32f4xx.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_gpio.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_rcc.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_cortex.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_pwr.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_uart.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_dma.c
  ${STM32_HAL_PATH}/Drivers/CMSIS/NN/Source/ConvolutionFunctions/arm_convolve_s8.c
  ${STM32_HAL_PATH}/Drivers/CMSIS/NN/Source/ConvolutionFunctions/arm_nn_mat_mult_kernel_s8_s16.c
  ${STM32_HAL_PATH}/Drivers/CMSIS/NN/Source/NNSupportFunctions/arm_q7_to_q15_with_offset.c
)

set_target_properties(f429-mnist PROPERTIES SUFFIX ".elf")

target_include_directories(f429-mnist PRIVATE
  ${STM32F4_DIR}
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Inc
  ${STM32_HAL_PATH}/Drivers/CMSIS/Core/Include
  ${STM32_HAL_PATH}/Drivers/CMSIS/DSP/Include
  ${STM32_HAL_PATH}/Drivers/CMSIS/Device/ST/STM32F4xx/Include
  ${STM32_HAL_PATH}/Drivers/CMSIS/NN/Include
)

target_compile_definitions(f429-mnist PRIVATE
  STM32F429xx
  USE_HAL_DRIVER
)

target_link_options(f429-mnist PRIVATE
  -T${STM32F4_DIR}/stm32f429.ld
  -nostartfiles
  -lgcc
)

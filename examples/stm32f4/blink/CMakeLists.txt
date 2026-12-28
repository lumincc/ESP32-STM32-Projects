cmake_minimum_required(VERSION 3.20)
project(blink C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Skeleton only: no arm-none-eabi-gcc or STM32Cube/HAL SDK was found locally
# (see docs/decisions/lane-stm32.md). Set STM32_HAL_PATH to a local
# STM32F4 HAL checkout once the toolchain is installed, then build.
if(NOT DEFINED STM32_HAL_PATH)
  message(FATAL_ERROR "STM32_HAL_PATH is not set. Install arm-none-eabi-gcc and a STM32Cube HAL checkout first.")
endif()

add_executable(blink main.c)

target_include_directories(blink PRIVATE
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Inc
  ${STM32_HAL_PATH}/Drivers/CMSIS/Include
  ${STM32_HAL_PATH}/Drivers/CMSIS/Device/ST/STM32F4xx/Include
)

target_compile_definitions(blink PRIVATE
  STM32F407xx
  USE_HAL_DRIVER
)

target_link_libraries(blink PRIVATE
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_gpio.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_rcc.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_cortex.c
)

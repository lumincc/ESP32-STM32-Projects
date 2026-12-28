cmake_minimum_required(VERSION 3.20)
project(uc1609 C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT DEFINED STM32_HAL_PATH)
  message(FATAL_ERROR "STM32_HAL_PATH is not set. Point it at a STM32CubeF4 checkout.")
endif()

set(STM32F4_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../cmake)

add_executable(uc1609
  main.c
  stm32f4xx_hal_msp.c
  syscalls.c
  ${STM32_HAL_PATH}/Drivers/CMSIS/Device/ST/STM32F4xx/Source/Templates/gcc/startup_stm32f407xx.s
  ${STM32_HAL_PATH}/Drivers/CMSIS/Device/ST/STM32F4xx/Source/Templates/system_stm32f4xx.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_gpio.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_rcc.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_cortex.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_pwr.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_uart.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_dma.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_spi.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_tim.c
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_tim_ex.c
)

target_include_directories(uc1609 PRIVATE
  ${STM32F4_DIR}
  ${STM32_HAL_PATH}/Drivers/STM32F4xx_HAL_Driver/Inc
  ${STM32_HAL_PATH}/Drivers/CMSIS/Core/Include
  ${STM32_HAL_PATH}/Drivers/CMSIS/Device/ST/STM32F4xx/Include
)

target_compile_definitions(uc1609 PRIVATE
  STM32F407xx
  USE_HAL_DRIVER
)

target_link_options(uc1609 PRIVATE
  -T${STM32F4_DIR}/stm32f407.ld
  -nostartfiles
  -lgcc
)

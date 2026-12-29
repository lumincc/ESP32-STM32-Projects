# bno055 — STM32F407 Bosch BNO055 9-axis IMU

## 目的

Read accelerometer, gyroscope, temperature, Euler angles, and
quaternion data from a BNO055 over I2C1 and print them over UART.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 100 kHz, 7-bit addressing. The chip at 7-bit address
0x29 (handle `hi2c1`) is checked via chip ID register 0x0A
(0x0A), then accelerometer (0x08), gyroscope (0x0E),
temperature (0x15), Euler (0x1A), and quaternion (0x20) blocks
are read with `HAL_I2C_Mem_Read` and printed as signed
little-endian values over USART2 (PA2/PA3, 115200 8N1).
Units are raw register values; conversion factors are
configurable by the caller. Independent rewrite; upstream
reference is d-mironov/Bosch-BNO055-STM32 (MIT) — this
implementation is not production-grade, uses no interrupt or
DMA, and needs measured verification.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | BNO055 module, 7-bit address 0x29 |
| I2C1 SDA | PA7 | BNO055 module, 7-bit address 0x29 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `bno055 ready`, then every 500 ms
prints `acc_x`, `acc_y`, `acc_z`, `gyro_x`, `gyro_y`, `gyro_z`,
`temp_c`, `heading`, `roll`, `pitch`, and `quat_w/x/y/z`.
Absent or bad chip ID prints `no device` or `bad chip id`.

## 构建

```sh
cmake -S examples/stm32f4/bno055 -B build/bno055 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/bno055
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
BNO055 module wired to PA6/PA7 and compare Euler/quaternion
values against a known orientation.

## 状态

Build VERIFIED (Round 28). Hardware INCONCLUSIVE — BNO055 module
availability was not confirmed and flashing/reading were not run.

## 深度文档（Round 45）

### 原理

`bno055` 通过 I2C1 以轮询方式读取 BNO055 姿态传感器：先用
`HAL_I2C_IsDeviceReady` 探测 7 位地址 0x29，再读芯片 ID 寄存器
0x0A 并校验为 0x0A，之后每 500 ms 读取加速度（0x08，6 字节）、
陀螺仪（0x0E，6 字节）、温度（0x15，1 字节）、欧拉角（0x1A，6 字节）
与四元数（0x20，8 字节）。所有多字节字段都是小端 `int16`，由
`le16()` 拼接；打印走手工十进制格式化（`print_u16` / `print_signed`），
不依赖 `printf`。每组读取失败时打印 `read fail` 并延时 200 ms 重试，
温度/欧拉角/四元数是独立的可选读取，失败时跳过该组而非终止主循环。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| I2C1 SCL | PA6 (`GPIO_AF4_I2C1`) | `GPIO_MODE_AF_PP`，`GPIO_PULLUP` |
| I2C1 SDA | PA7 (`GPIO_AF4_I2C1`) | 同上 |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | BNO055 | 7 位地址 0x29（`BNO055_ADDR = 0x29U << 1`） |

I2C 参数：100 kHz、`I2C_ADDRESSINGMODE_7BIT`、`I2C_DUTYCYCLE_2`，
`HAL_I2C_Mem_Read` 超时 100 ms。模块上拉电阻由 `GPIO_PULLUP` 与
模块自带上拉共同决定，100 kHz 下足够；提高到 400 kHz 时需确认
外部上拉阻值。

### 关键参数与调优

- 芯片 ID 校验 `chip_id != 0x0A` 是硬门槛：地址错、接线错或模块
  未上电都会走 `bad chip id` 分支并永久延时循环，便于区分
  “无器件”与“器件不匹配”。
- `BNO055_PAGE0` 定义了但未使用：本例只读 Page 0 寄存器，
  不写 `PAGE_ID`，因此模块必须处于默认 Page 0；若模块被其它
  程序切到 Page 1，读取结果会错位。
- 采样周期 500 ms：适合姿态显示；提高刷新率时把 `HAL_Delay(500)`
  降到 100 ms 量级，并注意 I2C 事务开销与温度/欧拉角的可选
  读取失败时的重试节奏。
- `le16` 把低字节在前拼成 `int16`：加速度/陀螺仪/欧拉角/四元数
  均按此解码；若把字节序颠倒，符号与量级都会出错。
- 温度是 `int8` 原始值（1 LSB = 1 °C），`print_signed((int16_t)(int8_t)tbuf[0])`
  显式做符号扩展，避免把负温当作大正数打印。

### 预期输出与故障排查

预期输出：`bno055 ready` 后依次打印 `acc_x=` / `acc_y=` / `acc_z=` /
`gyro_x=` / `gyro_y=` / `gyro_z=` / `temp_c=` / `heading=` / `roll=` /
`pitch=` / `quat_w=` / `quat_x=` / `quat_y=` / `quat_z=`，每 500 ms
一轮。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `no device` | 地址/接线/上电问题 | 用 `i2c-it` 扫描确认 0x29 存在 |
| `bad chip id` | 读到非 0x0A | 检查 Page 0 与模块型号，确认 0x29 |
| `read fail` 循环 | I2C 事务超时/ACK 丢失 | 检查 PA6/PA7 上拉与线长 |
| 欧拉角/四元数缺失 | 对应寄存器读取失败 | 该组为可选读取，单独检查 0x1A/0x20 |
| 数值符号错误 | 字节序或符号扩展问题 | 确认 `le16` 低字节在前，温度走 `int8` |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 BNO055 验证。

# am2320 — STM32F407 AM2320 temperature/humidity sensor

## 目的

Initialize an AM2320 over I2C1 (PB8/PB9) and read temperature
and humidity, printing them over UART.

## 原理

PB8/PB9 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 100 kHz, 7-bit addressing. `am2320_Init()` checks the
device at 7-bit address 0x23. `am2320_GetTemperatureAndHumidity()`
sends command `03 00 00 04`, waits 500 ms, and reads 4 bytes:
humidity big-endian (`rh_x10`) and temperature big-endian
(`temp_x10`, signed). Results print over USART2 (PA2/PA3,
115200 8N1). Independent rewrite; upstream reference is
SimpleMethod/STM32-AM2320 (MIT, library files only) — this
implementation is rewritten for HAL and adds the full CubeMX
project structure.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PB8 | AM2320 module, 7-bit address 0x23 |
| I2C1 SDA | PB9 | AM2320 module, 7-bit address 0x23 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `am2320 ready`, then every 2 seconds
prints `rh_x10=NNNNN` and `temp_x10=NNNNN`. If the sensor is
absent it prints `no device` and halts. Read failures print
`read fail` and retry.

## 构建

```sh
cmake -S examples/stm32f4/am2320 -B build/am2320 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/am2320
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
AM2320 module wired to PB8/PB9 and check plausible temperature
and humidity values.

## 状态

Build VERIFIED (Round 30). Hardware INCONCLUSIVE — AM2320 module
availability was not confirmed and flashing/reading were not run.

## 深度文档（Round 45）

### 原理

`am2320` 通过 I2C1 读温湿度：`am2320_Init` 用 `HAL_I2C_IsDeviceReady`
探测 7 位地址 0x23；`am2320_GetTemperatureAndHumidity` 先发送
Modbus 风格读命令 `{0x03, 0x00, 0x00, 0x04}`（功能码 03、起始
地址 0、读 4 个字节），延时 500 ms 后再接收 4 字节响应，前 2 字节
为湿度（大端 `uint16`，单位 0.1 %RH），后 2 字节为温度（大端
`int16`，单位 0.1 °C）。每 2 s 读一次，失败打印 `read fail`
并延时 1 s 重试。注意 AM2320 的 I2C 模式下发送命令后传感器
需要一段时间准备数据，500 ms 的等待是协议时序的一部分。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| I2C1 SCL | PB8 (`GPIO_AF4_I2C1`) | `GPIO_MODE_AF_PP`，`GPIO_PULLUP` |
| I2C1 SDA | PB9 (`GPIO_AF4_I2C1`) | 同上 |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | AM2320 温湿度传感器 | 7 位地址 0x23（`AM2320_ADDR = 0x23U << 1`） |

注意：本例把 I2C1 映射到 PB8/PB9（AF4），与 `bno055` / `i2c-it`
使用的 PA6/PA7 映射不同；同一块板上只能选一种映射，换引脚时
必须同步修改 `gpio.Pin` 与 `HAL_GPIO_Init` 的端口参数。

### 关键参数与调优

- 命令 `{0x03, 0x00, 0x00, 0x04}`：功能码 03 + 起始寄存器 0x0000
  + 长度 4 字节；响应不带帧头/CRC，直接是 4 个数据字节。
  若改用带 CRC 的完整 Modbus 帧，发送与接收长度都要同步调整。
- 发送后等待 500 ms：AM2320 内部采样与转换需要时间，过短
  会读到旧数据或 NACK；提高采样率时不要把这个等待降到
  100 ms 以下，除非确认模块支持快速模式。
- 大端解码 `data[0] << 8 | data[1]`：湿度与温度都是高字节
  在前，与 `bno055` 的小端 `le16` 相反；颠倒字节序会得到
  明显不合理的数值。
- 采样周期 2 s：传感器响应时间量级；更快轮询只会重复
  读到同一组数据。`read fail` 后延时 1 s 再试，避免总线
  连续报错。
- `am2320_Init` 只做一次探测：若上电后模块未就绪会进入
  `no device` 死循环；现场调试时先用 `i2c-it` 确认 0x23
  可见再排查本例。

### 预期输出与故障排查

预期输出：`am2320 ready` 后每 2 s 打印 `rh_x10=`（湿度 ×10）
与 `temp_x10=`（温度 ×10，带符号）。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `no device` | 地址/引脚映射/上电问题 | 用 `i2c-it` 扫描确认 0x23；核对 PB8/PB9 |
| `read fail` 循环 | 命令时序或总线错误 | 确认发送后 500 ms 等待与 100 ms 超时 |
| 数值明显异常 | 字节序颠倒 | 确认高字节在前的大端解码 |
| 温度恒为负数 | 符号处理错误 | 温度按 `int16` 解码，湿度按 `uint16` |
| 读数不更新 | 轮询过快 | 保持 2 s 周期，确认模块采样完成 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 AM2320 验证。

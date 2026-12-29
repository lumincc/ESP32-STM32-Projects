# sds011 — STM32F407 SDS011 laser dust sensor

## 目的

Receive SDS011 PM2.5 / PM10 data frames over USART1 using
interrupt-driven receive, validate the frame checksum, and
print the concentrations as 0.1 µg/m³ units.

## 原理

PA9/PA10 are `GPIO_AF7_USART1` at 9600 8N1. The sensor
streams 10-byte data frames autonomously (about once per
second in query mode or continuously in reporting mode):

```
AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB
```

`HAL_UART_Receive_IT` arms a one-byte receive; the
`USART1_IRQHandler`/`HAL_UART_RxCpltCallback` pair collects
bytes into a 10-byte frame buffer, resynchronizing on the
0xAA header byte. `process_frame()` checks the header
(0xAA/0xC0), the trailer (0xEB), and the checksum (sum of
bytes 1-6, stored at byte 7), then decodes the
little-endian PM2.5 (bytes 2-3) and PM10 (bytes 4-5)
values in 0.1 µg/m³ units. Invalid frames print
`bad frame`. Independent rewrite; no reference
implementation was copied.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX | PA9 | SDS011 RX |
| USART1 RX | PA10 | SDS011 TX |

## 预期行为

After flashing, UART prints `sds011 ready`, then per frame
`pm25_x10=NNNNN` and `pm10_x10=NNNNN` (divide by 10 for
µg/m³), or `bad frame` for corrupt frames.

## 构建

```sh
cmake -S examples/stm32f4/sds011 -B build/sds011 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/sds011
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
SDS011 module on PA9/PA10 (9600 8N1) and check the PM readings.

## 状态

Build VERIFIED (Round 41). Hardware INCONCLUSIVE — SDS011
availability was not confirmed and flashing/reading were
not run.

## 深度文档（Round 47）

### 原理

`sds011` 用 USART1 中断接收 SDS011 的 10 字节数据帧：
`AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB`，
PM2.5/PM10 为小端 `uint16`（单位 0.1 µg/m³）。接收回调在
`frame_index == 0` 时只接受 `0xAA` 开头，其余字节一律丢弃，
实现帧同步；集满 10 字节后置 `frame_ready`，主循环调用
`process_frame` 校验帧头 `0xAA`、命令 `0xC0`、帧尾 `0xEB`
与校验和（字节 1–6 累加等于字节 7），通过后打印
`pm25_x10` / `pm10_x10`，不通过打印 `bad frame`。波特率
9600（SDS011 出厂默认），与 115200 的其它 UART 实例不同。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART1 TX | PA9 (`GPIO_AF7_USART1`) | 9600 8N1 |
| USART1 RX | PA10 (`GPIO_AF7_USART1`) | 中断接收 |
| 器件 | SDS011 空气质量传感器 | 9600 8N1，10 字节帧 |

UART 参数：9600、8 数据位、1 停止位、无校验、
`UART_HWCONTROL_NONE`，`HAL_NVIC_SetPriority(USART1_IRQn, 2U, 0U)`。

### 关键参数与调优

- 帧同步只看 `0xAA`：噪声字节会被丢弃直到下一个 `0xAA`，
  但若噪声里恰好出现 `0xAA`，随后 9 字节会被当作帧并
  在校验阶段被拒绝——`bad frame` 计数即反映这种情况。
- 校验和用 `uint8_t` 累加：字节 1–6 之和超过 255 时自然
  回绕，与 SDS011 的校验定义一致（模 256 求和）。
- `frame_ready` 与 `frame_index` 在中断回调里写、主循环里
  读：`frame_ready` 是普通 `uint8_t` 而非 `volatile`，
  单核下因主循环每 10 ms 轮询一次通常能读到新值，
  但严格来说应声明 `volatile` 防止编译器缓存。
- 接收回调每次都重新武装 `HAL_UART_Receive_IT`：缺失这一步
  只收到第一个字节；本例在 `0xAA` 丢弃分支里也重新武装。
- SDS011 帧率约 1 Hz：主循环 10 ms 轮询足够及时处理，
  无需在中断里解析。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组 `pm25_x10=` /
`pm10_x10=`；帧损坏时打印 `bad frame`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无任何帧 | 波特率/接线错误 | 核对 9600 8N1 与 PA9/PA10 |
| 频繁 `bad frame` | 校验和或帧尾不匹配 | 检查帧格式与波特率 |
| 只收到部分帧 | 接收未重新武装 | 确认每个分支都 `HAL_UART_Receive_IT` |
| 数值明显偏大 | 字节序颠倒 | 确认低字节在前的小端解码 |
| 数值恒为 0 | 传感器未预热/无采样 | 等待传感器预热后观察 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证。

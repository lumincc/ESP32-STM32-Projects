# CSI Pose RX

## 目的

单块 ESP32-S3 作为接收端，在指定 2.4 GHz 信道上以混杂模式接收无线帧，采集 CSI 并把每个子载波对的幅度打包为固定 130 字节二进制帧，经 UART1 高速串口输出，供上位机采集。范围仅限接收与幅度提取，不包含姿态估计、主机推理或多板阵列。

## 原理

固件初始化 NVS、网络接口与默认事件循环后，以 STA 模式启动 Wi-Fi 但不关联任何网络，随后设定信道（默认 1，`WIFI_SECOND_CHAN_NONE`）并开启混杂模式。ESP-NOW 初始化后注册接收回调，仅计数收到的 ESP-NOW 帧。CSI 回调收到每个样本时，先校验 `data`、`data->buf` 非空且 `data->len >= 112`（56 对 × 2 字节），不满足则计入丢弃计数并跳过；满足时由纯函数 `build_frame` 组装帧：每个子载波对取 `I = (int16_t)buf[2*i]`、`Q = (int16_t)buf[2*i+1]`，幅度为 `sqrt(I*I + Q*Q)`（平方和用 `uint32` 计算），原样存为 `uint16`，不做缩放。回调随后用 `uart_write_bytes(UART_NUM_1, frame, 130)` 发出，不做限流，每次 CSI 回调恰好发出一帧。统计任务每 1 秒在 UART0 控制台打印已发帧数、丢弃数、ESP-NOW 接收数与上一秒的帧速率。回调与统计任务间共享的计数器使用 `volatile uint32_t`，仅做自增，不加互斥。

帧格式固定为 130 字节，所有多字节字段均为小端：

| 偏移 | 长度 | 字段 | 说明 |
| --- | --- | --- | --- |
| 0 | 2 | magic | `'C'`、`'P'`（0x43、0x50） |
| 2 | 1 | version | uint8，固定 1 |
| 3 | 1 | subcarrier_count | uint8，固定 56 |
| 4 | 4 | seq | uint32 LE，每发出一帧递增 |
| 8 | 1 | rssi | int8，来自 `wifi_csi_info_t.rx_ctrl.rssi` |
| 9 | 1 | channel | uint8，来自 `wifi_csi_info_t.rx_ctrl.channel` |
| 10 | 2 | reserved | uint16 LE，固定 0 |
| 12 | 112 | amplitudes[56] | uint16 LE，56 个子载波对的幅度 |
| 124 | 4 | timestamp | uint32 LE，`rx_ctrl.timestamp` 低 32 位 |
| 128 | 2 | checksum | uint16 LE，字节 0..127 求和模 65536 |

UART1 独立承载二进制帧，波特率默认 921600、8N1、无流控；控制台日志仍走 UART0 默认波特率。CSI 配置启用 `lltf_en`、`htltf_en`、`stbc_htltf2_en`、`ltf_merge_en`、`channel_filter_en`（ESP32-S3 上的旧字段）。采样率取决于发送端发包速率，固件不节流；每秒实际帧数由统计任务在控制台报告。

## 接线

不需要外部器件。UART1 引脚如下：

| 信号 | 默认引脚 | 配置项 |
| --- | --- | --- |
| UART1 TX | GPIO 17 | `CSI_POSE_RX_UART_TX_GPIO` |
| UART1 RX | GPIO 18 | `CSI_POSE_RX_UART_RX_GPIO` |

仅需 USB 数据线连接 ESP32-S3 开发板与主机，用于烧录与 UART0 控制台日志。UART1 TX 接上位机接收端 RX，波特率须与上位机一致（默认 921600）。

## 预期行为

启动后在 UART0 控制台打印就绪行（含信道、UART1 波特率与引脚）。此后每秒打印一条统计行，形如：

```text
I (1234) csi_pose_rx: stats: frames=120 dropped=0 espnow_rx=5 frames/s=120
```

UART1 上持续输出 130 字节二进制帧，无文本日志。无发送端发包时帧数与帧速率保持为 0；收到 CSI 样本不足 112 字节时丢弃计数增加。

## 构建

```sh
. ~/esp/esp-idf/export.sh
cd examples/esp32s3/csi-pose-rx
idf.py set-target esp32s3
idf.py menuconfig   # 配置 CSI Pose RX Configuration 中的信道、波特率与引脚
idf.py build
```

## 烧录与验证

```sh
idf.py -p /dev/ttyUSB0 flash monitor
```

烧录由操作者执行。验证方法：UART0 控制台应出现就绪行与每秒统计行；UART1 以 921600 8N1 读取时应收到连续 130 字节帧，首两字节为 `43 50`、版本字节为 1、子载波计数为 56，尾部校验和等于前 128 字节求和模 65536。帧速率取决于发送端发包速率，以统计行报告为准。

## 状态

硬件验证：INCONCLUSIVE（未烧录、未监测，未接入发送端）。构建验证：VERIFIED，`idf.py fullclean && idf.py build` 退出码 0，`warning:` 计数 0，`csi-pose-rx.bin` 大小 748800 字节（0xb6d00）。

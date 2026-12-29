# ch348 — ESP32-S3

## 目的

演示 CH348/CH9344 USB 多 UART 扩展：ESP32-S3 作为 USB
主机枚举 CH348，认领其 CDC 数据接口，把 8 路 USB UART
收到的字节存入环形缓冲并回显；同时保留 2 路本地 UART
回显任务，总计 2 本地 + 8 USB UART。

## 原理

USB 部分复用 ESP-IDF 5.5 通用 USB Host Library
（与 `uac2-host` 的枚举流程一致）：`usb_lib_task`
安装 Host 并循环 `usb_host_lib_handle_events`；
`client_task` 注册客户端，回调把新设备地址记入
`pending_new`，随后 `open_device` 打开设备、读
设备描述符，并用 `usb_host_get_config_desc` 取
完整配置描述符（`wTotalLength` 字节），逐描述符
扫描接口与端点。只认领 class 0x02 或 0x10 且
同时具备 Bulk IN 与 Bulk OUT 端点的接口，最多
8 个；每个通道分配 64 字节 IN/OUT 传输对象，
IN 完成回调把字节写入 256 字节环形缓冲并以
OUT 传输回显，再重新提交 IN。本地 UART1/UART2
各以 115200 baud 读字节并回写。CH348 直接接
原生 USB 根端口，不支持 USB Hub。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_CH348_HOST_PRIORITY` | 20 | USB 库任务优先级；客户端任务低一档（19） |
| `CONFIG_CH348_ENUM_INTERVAL_MS` | 1000 | 设备数与通道统计打印间隔；范围 100–5000 |
| 本地 UART1 | 115200, TX GPIO 17, RX GPIO 16 | `CONFIG_CH348_LOCAL_UART1_*` |
| 本地 UART2 | 115200, TX GPIO 18, RX GPIO 21 | `CONFIG_CH348_LOCAL_UART2_*` |
| USB 通道上限 | 8 | `MAX_CHANNELS` |
| 环形缓冲 | 256 字节/通道 | `RING_SIZE`；满时计数 `overflow` |
| 传输缓冲 | 64 字节 | `TRANSFER_SIZE`，IN `num_bytes` 固定 64 |

### 枚举与回显流程

1. `usb_lib_task` 安装 Host 并循环处理库事件；
   无客户端时释放全部设备。
2. `client_task` 注册客户端，回调只记录新设备
   地址；主循环逐地址调用 `open_device`。
3. `open_device` 取完整配置描述符，扫描 Bulk
   IN/OUT 端点，认领 CDC 数据接口并提交 IN。
4. IN 完成回调写环形缓冲、提交 OUT 回显、
   重新提交 IN；`app_main` 每 1 秒打印
   `rx`/`echo`/`overflow` 统计。

### 故障排查

- 无 `USB Host installed`：Host 安装失败，
  检查原生 USB 口是否被其他用途占用。
- 无 `chN claimed`：配置描述符中未找到
  Bulk IN+OUT 的 class 0x02/0x10 接口；
  确认 CH348 插入后重新插拔一次。
- `Claim iface N failed`：接口已被其他
  客户端认领或端点不存在；先查接线。
- 本地 UART 无回显：查 TX/RX 引脚与
  波特率（默认 115200）。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| USB Host 数据线 | ESP32-S3 原生 USB 口（GPIO 19/20） | `peripheral_map` 固定为 `BIT0` |
| CH348 USB | USB-A 转接头 / OTG 线 | 直接接根端口，不支持 Hub |
| 本地 UART1 TX/RX | GPIO 17 / GPIO 16 | `CONFIG_CH348_LOCAL_UART1_*` |
| 本地 UART2 TX/RX | GPIO 18 / GPIO 21 | `CONFIG_CH348_LOCAL_UART2_*` |

CH348/CH9344 模组可用性未确认，硬件状态记
INCONCLUSIVE。USB 口兼作烧录口，烧录与枚举
分开进行。

### 接线要点

- USB 通道数由配置描述符决定（最多 8）；
  接口认领失败的通道跳过，其余继续。
- 本地 UART 任务与 USB 任务并行运行；
  本地回显不依赖 USB 设备。

## 预期行为

烧录后串口打印 `USB Host installed`、
`USB client registered` 与本地 UART 配置，
之后每 1 秒打印 `USB lib: N device(s) attached,
M channel(s)` 与通道统计。插入 CH348 后打印
VID/PID、候选接口与 `chN claimed`；USB UART
收到字节时打印 `chN rx ...` 并回显，本地
UART 收到字节时打印 `Local UARTN rx ...`。

### 预期输出示例

```text
CH348 multi-UART: 2 local UART + up to 8 USB UART
USB Host installed, peripheral_map 0x1
USB client registered
Local UART1: TX GPIO 17, RX GPIO 16, 115200 baud
Device addr 1: VID 0x1A86 PID 0x55D4 bcdUSB 0x0200 class 0x00, 1 config(s)
  candidate iface 1 alt 0 class 0x10 sub 0x00 IN 0x81 (mps 64) OUT 0x02 (mps 64)
ch0 claimed iface 1 (IN 0x81, OUT 0x02)
8 CH348 UART channel(s) active
ch0 rx 3 bytes, ring 3/256
USB lib: 1 device(s) attached, 8 channel(s)
ch0: rx 3 echo 3 overflow 0 ring 3/256
```

## 构建

```bash
cd examples/esp32s3/ch348
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：插入 CH348 后确认 `chN claimed` 与
通道统计；向任一路 USB UART 或本地 UART
发字节，确认回显与统计增长。

### 验证要点

- 插入后应看到 VID/PID 与最多 8 个通道；
  无 CDC 接口时打印 `No CDC data interfaces`。
- USB UART 收到字节时 `rx` 与 `echo` 同步增长；
  环形缓冲满时 `overflow` 增长。
- 本地 UART 回显不依赖 USB 设备。

## 状态

构建 VERIFIED（Round 33，`ch348.bin` 0x3b370 字节，
0 warnings）。硬件未烧录验证，记 INCONCLUSIVE；
CH348/CH9344 模组可用性未确认，USB Hub 不支持，
未运行的验证明说未运行。

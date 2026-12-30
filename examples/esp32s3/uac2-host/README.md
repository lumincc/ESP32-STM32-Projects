# uac2-host — ESP32-S3

## 目的

演示 ESP32-S3 作为 USB 主机枚举 USB 设备，解析 USB Audio
Class 2（UAC2）配置描述符，打印 Audio Control / Audio
Streaming 接口、时钟拓扑与流状态报告；明确标出
isochronous 音频传输尚未实现。

## 原理

本实例用 ESP-IDF 的通用 USB Host Library：`usb_lib_task`
调用 `usb_host_install` 后循环 `usb_host_lib_handle_events`，
在 `USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS` 时调用
`usb_host_device_free_all`。`client_task` 用
`usb_host_client_register` 注册客户端，回调把新设备地址记入
`pending_new`，随后 `enumerate_device` 调用
`usb_host_device_open`、`usb_host_get_device_descriptor`、
`usb_host_device_info` 和 `usb_host_get_active_config_descriptor`。
`log_interfaces` 先打印接口列表，随后
`parse_uac2_descriptors` 从偏移 9 开始按 `wTotalLength`
逐个走查描述符，分类音频描述符并汇总时钟拓扑。
枚举后立即 `usb_host_device_close`，不认领任何端点。
`app_main` 每 `CONFIG_UAC2_ENUM_INTERVAL_MS`（默认 1000 ms）
打印 `usb_host_lib_info` 的设备数与当前流状态。主机任务
优先级为 `CONFIG_UAC2_HOST_PRIORITY`（默认 20），
客户端任务低一档。

### 描述符分类

接口描述符（类型 0x04）按 class 0x01 的 subclass 分类：

| subclass | 含义 |
| --- | --- |
| 0x00 | Audio Control（AC） |
| 0x01 | Audio Streaming（AS） |
| 0x02 | MIDI Streaming |

Audio Control 类专有描述符（类型 0x24）按 subtype 解析：

| subtype | 名称 | 解析内容 |
| --- | --- | --- |
| 0x01 | Header | `bcdADC`（偏移 3，小端），AC 接口 `wTotalLength`（偏移 4，4 字节小端） |
| 0x02 | Input Terminal | `bTerminalID`（偏移 2），`wTerminalType`（偏移 3，小端） |
| 0x03 | Output Terminal | 同 Input Terminal 布局 |
| 0x04 | Mixer Unit | `bUnitID`（偏移 2），输入单元 ID 列表（偏移 3 起，数量为 `bLength - 3`） |
| 0x05 | Selector Unit | `bUnitID`，输入单元 ID 列表（同 Mixer 布局） |
| 0x06 | Feature Unit | `bUnitID`，输入单元 ID（偏移 3） |
| 0x07 | Processing Unit | `bUnitID`，`bNrInPins`（偏移 3）后的输入单元 ID 列表 |
| 0x08 | Extension Unit | `bUnitID`（偏移 2） |
| 0x0A | Clock Selector Unit | `bUnitID`，`bNrInPins`（偏移 3），输入时钟 ID 列表 |
| 0x0B | Clock Source Unit | `bUnitID`，`bmClockType`（偏移 3） |
| 0x0C | Clock Valid Source | `bUnitID`，`bNrInPins`，输入时钟 ID 列表 |

Audio Streaming 类专有描述符（类型 0x25）按 subtype 解析：

| subtype | 名称 | 解析内容 |
| --- | --- | --- |
| 0x01 | AS Interface Header | `bTerminalLink`（偏移 2），`bDelay`（偏移 3），`wFormatTag`（偏移 4，小端） |
| 0x02 | Input Terminal | 不使用，仅打印提示 |
| 0x03 | Output Terminal | 仅打印提示 |
| 0x06 | Type I Format | `bFormatType`、`bNrChannels`、`bSubslotSize`、`bmBitsPerSample`、`wFormatTag`（偏移 6，小端）；长度足够时取偏移 8 的首个 4 字节小端采样率为首选速率 |
| 0x07 | Type II Format | 同 Type I 布局；其后跟 32 字节采样率表，首个 4 字节小端值记为首选速率 |
| 0x08 | Type III Format | `bFormatType`（偏移 2），随后为 4 字节小端采样率列表，首个值记为首选速率 |

端点描述符（类型 0x05）在 AS 接口下打印
`bEndpointAddress`、`bmAttributes`（低 2 位为传输类型，
1 表示 isochronous）、`wMaxPacketSize`（小端）与
`bInterval`。

### 时钟拓扑遍历

走查时，Clock Selector、Clock Source 与 Clock Valid
Source 单元被收集进有界表（上限为
`CONFIG_UAC2_HOST_CLOCK_TABLE_SIZE`，默认 32，超限打印
警告并丢弃）。走查结束后打印 `clock topology` 段，逐个
列出时钟单元及其输入；同时对每个 AS 接口的
`bTerminalLink` 解析目标 ID，标注其是否在已见终
端 ID 列表或时钟表中出现。终端 ID 列表与 AS 接口
记录同样有界，超限时打印警告。

### 流状态报告

流状态由 `stream_state_t`（`ST_IDLE` / `ST_RUNNING`）
表示，仅由 `client_task` 写入，`app_main` 只读用于
心跳打印，因此不需要互斥。解析到至少一个 AS 接口
时进入 `ST_RUNNING` 并打印
`stream state: START (interface %d alt %d, rate %u Hz)`；
设备消失（`DEV_GONE`）或解析未发现 AS 接口时进入
`ST_IDLE` 并打印 `stream state: STOP`。这只是串口
状态报告，不代表音频数据在传输。

ESP-IDF v5.5.6 没有可用的 UAC2 isochronous 音频驱动，
因此本实例不认领音频端点、不做 isochronous 传输、
不处理反馈端点；降级范围即为描述符解析加状态报告。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_UAC2_HOST_PRIORITY` | 20 | USB 库任务优先级；范围 10–20。客户端任务低一档（19） |
| `CONFIG_UAC2_ENUM_INTERVAL_MS` | 1000 | 设备数与流状态打印间隔；范围 100–5000 |
| `CONFIG_UAC2_HOST_CLOCK_TABLE_SIZE` | 32 | 描述符解析时跟踪的时钟选择器/源单元上限；范围 8–64 |
| `peripheral_map` | `BIT0` | 原生 USB 口（GPIO 19/20）；固定，不可配置 |
| `intr_flags` | `ESP_INTR_FLAG_LEVEL1` | USB Host 中断配置 |
| `max_num_event_msg` | 5 | 客户端事件队列深度 |
| `pending_new` 上限 | 128 | 设备地址数组上限 |

### 枚举流程

1. `usb_lib_task` 安装 Host 并循环处理库事件；
   无客户端时释放全部设备。
2. `client_task` 注册客户端，回调只记录新设备
   地址（`pending_new[addr]`）与设备消失标志，
   不直接枚举。
3. 主循环逐地址调用 `enumerate_device`：打开
   设备、读描述符、打印接口列表，再解析
   UAC2 描述符并打印时钟拓扑与 AS 终端链接。
4. 按解析结果更新流状态（`START` / `STOP`）。
5. 枚举后立即 `usb_host_device_close`，不认领
   任何端点。

### 故障排查

- 无 `USB Host installed`：USB Host 库安装失败，
  检查原生 USB 口是否被其他用途占用。
- 插入设备无反应：确认设备在插入后触发
  `USB_HOST_CLIENT_EVENT_NEW_DEV`；已插设备
  需重新插拔一次。
- class 0x01 未标记：接口描述符扫描按
  `wTotalLength` 与 `sizeof(val)` 边界截断；
  配置描述符过大时可能只扫描部分接口。
- 无 `clock topology` 条目：设备没有时钟选择器/
  源/有效源单元，或时钟表已满（打印警告）。
- 无音频输出：预期如此——ESP-IDF v5.5.6 无
  isochronous 音频传输，播放/采集/反馈端点
  未实现；流状态 `START` 仅表示解析到 AS 接口。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| USB Host 数据线 | ESP32-S3 原生 USB 口（GPIO 19/20） | `peripheral_map` 固定为 `BIT0` |
| 需连接 UAC 设备 | USB-A 转接头 / OTG 线 | — |

不使用额外 GPIO。连接的 UAC 设备需在插入时被枚举；
设备可用性未确认，硬件状态记 INCONCLUSIVE。

### 接线要点

- 原生 USB 口兼作烧录口；枚举时烧录口
  不可用，烧录与枚举分开进行。
- 设备需在 Host 安装后插入才能触发新设备
  事件；事先已插设备需重新插拔。

## 预期行为

烧录后串口打印 `USB Host installed`、`USB client registered`，
之后每 1 秒打印 `USB lib: N device(s) attached, stream state: ...`。
插入设备时打印 `Opened device addr N`、VID/PID、接口列表、
UAC2 描述符解析结果、时钟拓扑与 AS 终端链接；有 AS
接口时打印 `stream state: START ...`，随后打印
`Descriptor parsing only: no isochronous streaming in ESP-IDF v5.5.6`
并关闭句柄。设备拔出时打印 `stream state: STOP`。

### 预期输出示例

```text
UAC2 host descriptor parsing (no isochronous streaming in ESP-IDF v5.5.6)
USB Host installed, peripheral_map 0x1
USB client registered
USB lib: 0 device(s) attached, stream state: IDLE
Opened device addr 1
  VID 0x1234 PID 0x5678 bcdUSB 0x0200 device class 0x00, 1 config(s)
  interface 0 alt 0 class 0x01 sub 0x00 endpoints 1
  -> UAC candidate: class 0x01 sub 0x00
  audio interface 0 alt 0: Audio Control
  AC header: bcdADC 0x0300, wTotalLength 48
  clock topology: 1 clock unit(s)
    Clock Source 1: 0 input(s)
  stream state: START (interface 1 alt 1, rate 48000 Hz)
  Descriptor parsing only: no isochronous streaming in ESP-IDF v5.5.6
USB lib: 1 device(s) attached, stream state: RUNNING
```

## 构建

```bash
cd examples/esp32s3/uac2-host
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：插入一个 UAC 设备（或任意 USB 设备），确认枚举
与描述符解析日志、时钟拓扑、流状态变化；音频播放/
采集未实现，不应期待声音或采样数据。

### 验证要点

- 插入设备后应看到 `Opened device addr N` 与
  VID/PID；设备数打印应随之变化。
- 音频接口 class 0x01 打印 `UAC candidate` 及
  AC / AS 分类；AS 接口打印格式、端点与
  `bTerminalLink` 解析结果。
- 有 AS 接口时打印 `stream state: START`，拔出时
  打印 `stream state: STOP`；心跳行带
  `stream state: RUNNING` / `IDLE`。
- 枚举后打印 `Descriptor parsing only...` 并关闭
  句柄；无音频传输属预期。

## 状态

构建 VERIFIED：`idf.py fullclean && idf.py build`
退出码 0，`warning:` 计数 0，`uac2_host.bin` 大小
0x34aa0（216704 bytes）。硬件未烧录验证，记
INCONCLUSIVE；未运行的验证明说未运行。
ESP-IDF v5.5.6 无 isochronous 音频传输，本实例仅
做描述符解析与流状态报告，播放/采集/反馈端点
未实现。

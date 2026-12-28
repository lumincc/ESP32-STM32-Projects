# uac2-host — ESP32-S3

## 目的

演示 ESP32-S3 作为 USB 主机枚举 USB 设备，并识别 USB Audio Class
（UAC）接口；明确标出播放/采集与反馈端点尚未实现。

## 原理

本实例用 ESP-IDF 5.5 的通用 USB Host Library：`usb_lib_task`
调用 `usb_host_install` 后循环 `usb_host_lib_handle_events`，
在 `USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS` 时调用
`usb_host_device_free_all`。`client_task` 用
`usb_host_client_register` 注册客户端，回调把新设备地址记入
`pending_new`，随后 `enumerate_device` 调用
`usb_host_device_open`、`usb_host_get_device_descriptor`、
`usb_host_device_info` 和 `usb_host_get_active_config_descriptor`，
扫描配置描述符里的接口描述符，打印 VID/PID、速度与
接口 class/subclass，并把 class 0x01 标记为 UAC 候选。
ESP-IDF 5.5 内置 USB Host 只有通用枚举层，没有 UAC2
音频驱动，因此本实例不认领音频端点、不做 isochronous
传输、不处理反馈端点；`app_main` 每
`CONFIG_UAC2_ENUM_INTERVAL_MS`（默认 1000 ms）打印
`usb_host_lib_info` 的设备数。主机任务优先级为
`CONFIG_UAC2_HOST_PRIORITY`（默认 20），客户端任务低一档。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_UAC2_HOST_PRIORITY` | 20 | USB 库任务优先级；范围 10–20。客户端任务低一档（19） |
| `CONFIG_UAC2_ENUM_INTERVAL_MS` | 1000 | 设备数打印间隔；范围 100–5000 |
| `peripheral_map` | `BIT0` | 原生 USB 口（GPIO 19/20）；固定，不可配置 |
| `intr_flags` | `ESP_INTR_FLAG_LEVEL1` | USB Host 中断配置 |
| `max_num_event_msg` | 5 | 客户端事件队列深度 |
| `pending_new` 上限 | 128 | 设备地址数组上限 |

### 枚举流程

1. `usb_lib_task` 安装 Host 并循环处理库事件；
   无客户端时释放全部设备。
2. `client_task` 注册客户端，回调只记录新设备
   地址（`pending_new[addr]`），不直接枚举。
3. 主循环逐地址调用 `enumerate_device`：打开
   设备、读描述符、打印接口列表。
4. 枚举后立即 `usb_host_device_close`，不认领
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
- 无音频输出：预期如此——ESP-IDF 5.5 无
  UAC2 音频驱动，播放/采集/反馈端点未实现。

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
之后每 1 秒打印 `USB lib: N device(s) attached`。插入设备时
打印 `Opened device addr N`、VID/PID、接口列表；音频接口
打印 `UAC candidate`；随后打印 `Enumeration only: no audio
endpoint claimed...` 并关闭句柄。

### 预期输出示例

```text
UAC2 host enumeration framework (no audio driver)
USB Host installed, peripheral_map 0x1
USB client registered
USB lib: 0 device(s) attached
Opened device addr 1
  VID 0x1234 PID 0x5678 bcdUSB 0x0200 device class 0x00, 1 config(s)
  interface 0 alt 0 class 0x01 sub 0x00 endpoints 1
  -> UAC candidate: class 0x01 sub 0x00
  Enumeration only: no audio endpoint claimed, no playback/capture/feedback transfer implemented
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
日志与设备数变化；音频播放/采集未实现，不应期待声音
或采样数据。

### 验证要点

- 插入设备后应看到 `Opened device addr N` 与
  VID/PID；设备数打印应随之变化。
- 音频接口 class 0x01 打印 `UAC candidate`；
  非音频设备只打印接口列表。
- 枚举后打印 `Enumeration only...` 并关闭句柄；
  无音频传输属预期。

## 状态

构建 VERIFIED（Round 12）。硬件未烧录验证，记
INCONCLUSIVE；播放/采集/反馈端点未实现，未运行的验证
明说未运行。

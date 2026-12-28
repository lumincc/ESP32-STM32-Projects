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

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| USB Host 数据线 | ESP32-S3 原生 USB 口（GPIO 19/20） | `peripheral_map` 固定为 `BIT0` |
| 需连接 UAC 设备 | USB-A 转接头 / OTG 线 | — |

不使用额外 GPIO。连接的 UAC 设备需在插入时被枚举；
设备可用性未确认，硬件状态记 INCONCLUSIVE。

## 预期行为

烧录后串口打印 `USB Host installed`、`USB client registered`，
之后每 1 秒打印 `USB lib: N device(s) attached`。插入设备时
打印 `Opened device addr N`、VID/PID、接口列表；音频接口
打印 `UAC candidate`；随后打印 `Enumeration only: no audio
endpoint claimed...` 并关闭句柄。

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

## 状态

构建 VERIFIED（Round 12）。硬件未烧录验证，记
INCONCLUSIVE；播放/采集/反馈端点未实现，未运行的验证
明说未运行。

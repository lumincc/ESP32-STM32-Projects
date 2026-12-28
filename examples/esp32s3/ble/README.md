# ble — ESP32-S3

## 目的

演示 BLE GATT 服务与广播。

## 原理

使用 NimBLE(ESP32-S3 无经典蓝牙)。`app_main` 初始化 NVS 和
NimBLE 端口,注册 GAP 设备名,添加一个 GATT 服务(UUID 0x1234)
和一个可读特征(UUID 0x5678,值 `"lane-esp32"`),然后把回调
注册到 `ble_hs_cfg`,启动 host 任务。stack 同步后用
`ble_gap_adv_start` 以 500 ms 间隔广播。关键参数:设备名默认
`lane-esp32-ble`,服务 UUID 0x1234,特征 UUID 0x5678。

## 接线

不需要外部器件。手机或电脑的 BLE 扫描工具能看到广播。

| 设置 | 默认 | 可配置项 |
| --- | --- | --- |
| 设备名 | `lane-esp32-ble` | `CONFIG_BLE_DEVICE_NAME` |
| 服务 UUID | 0x1234 | (在 `main/main.c` 中) |
| 特征 UUID | 0x5678 | (在 `main/main.c` 中) |
| 广播间隔 | 500 ms | (在 `main/main.c` 中) |

用 `idf.py menuconfig` 在 *BLE Configuration* 里改设备名,或
直接编辑 `sdkconfig.defaults`。

## 预期行为

烧录后,串口打印设备地址和广播启动,例如:

```text
I (xxx) ble_gatt: Device address: XX:XX:XX:XX:XX:XX
I (xxx) ble_gatt: Advertising started as "lane-esp32-ble"
```

连接后读取特征 0x5678 应返回 `"lane-esp32"`。

## 构建

```bash
cd examples/esp32s3/ble
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行:

```bash
idf.py flash monitor
```

验证:用 BLE 扫描工具确认广播出现;连接并读取特征 0x5678,
确认返回 `"lane-esp32"`。

## 状态

构建 VERIFIED(Round 4)。广播与特征读取未烧录验证,记
INCONCLUSIVE,未运行的验证明说未运行。

# dht11-ble — ESP32-S3

## 目的

演示 DHT11 温湿度传感器通过 BLE GATT 特征以 Read 与 Notify 方式发布数据。

## 原理

DHT11 是单总线传感器：主机把数据线拉低 18 ms 后释放，传感器以
低脉冲加短/长高脉冲发送 40 bit（湿度整数、湿度小数、温度整数、
温度小数、校验和）。`dht11_read` 用 `esp_timer_get_time` 测量高
脉冲宽度，> 50 us 判为 1，其余为 0，并校验校验和。BLE 部分
使用 NimBLE：GATT 服务 UUID 0x1234、特征 UUID 0x5678，标志
`BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY`；`chr_access` 返回
最近一次采样文本，采样任务每 2 秒读一次并在订阅时用
`ble_gatts_notify_custom` 发送通知。`gap_event` 跟踪连接与订阅
状态，断开后重新广播。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| DHT11 DATA | GPIO 4 | `CONFIG_DHT11_GPIO` |
| DHT11 VCC | 3.3 V | — |
| DHT11 GND | GND | — |

DHT11 数据线默认上拉。采样周期默认 2000 ms，可用
`CONFIG_DHT11_SAMPLE_INTERVAL_MS` 修改；设备名默认
`lane-esp32-dht11`，可用 `CONFIG_DHT11_BLE_DEVICE_NAME` 修改。

## 预期行为

烧录后串口每 2 秒打印一次，例如：

```text
I (xxx) dht11_ble: DHT11 GPIO 4: humidity 45.0%, temp 24.0 C
```

BLE 扫描工具能看到 `lane-esp32-dht11` 广播；连接后读取特征
0x5678 返回最近采样文本（如 `hum=45.0,temp=24.0`），订阅通知
后每 2 秒收到一次通知。

## 构建

```bash
cd examples/esp32s3/dht11-ble
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：串口确认 DHT11 读数周期与格式；BLE 工具连接、读取
0x5678、订阅通知并确认每 2 秒收到通知。

## 状态

构建 VERIFIED（Round 6）。硬件读数与 BLE 通知未烧录验证，
记 INCONCLUSIVE，未运行的验证明说未运行。

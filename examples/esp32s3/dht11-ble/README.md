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

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_DHT11_GPIO` | 4 | 单总线数据线；输入时启用上拉 |
| `CONFIG_DHT11_SAMPLE_INTERVAL_MS` | 2000 | 范围 1000–60000；DHT11 需至少 1 秒间隔 |
| `CONFIG_DHT11_BLE_DEVICE_NAME` | `lane-esp32-dht11` | 广播与 GAP 设备名 |
| 广播间隔 | 500–510 ms | `itvl_min`/`itvl_max` |
| GATT UUID | 服务 0x1234 / 特征 0x5678 | 16 位 UUID |
| 脉冲阈值 | > 50 us 判 1 | 短高脉冲 ~28 us 为 0，长高脉冲 ~70 us 为 1 |

### 故障排查

- 读失败打印 `DHT11 read failed`：主机拉低
  18 ms 后等待 200 us 超时；确认数据线
  上拉与供电；采样间隔至少 1 秒。
- 校验失败：40 bit 中任一超时或校验和不
  等于前 4 字节之和即判失败；数据线
  抖动时重试。
- BLE 连不上：断开后自动重新广播；确认
  设备名 `lane-esp32-dht11` 与特征 0x5678。
- 通知收不到：需先订阅（`BLE_GAP_EVENT_SUBSCRIBE`）
  才发通知；未订阅时只支持 Read。

### 采样语义与边界

- 主机拉低 18 ms 后释放，再等 200 us
  超时窗口；40 bit 每位先等低再测
  高脉冲宽度，> 50 us 判 1。
- 校验和 = 前 4 字节之和；校验失败
  即判整帧失败，不发布数据。
- 采样间隔默认 2000 ms；DHT11 需
  至少 1 秒间隔，低于 1000 ms
  时 Kconfig 不允许。
- 通知只在 `subscribed` 且连接有效
  时发送；`last_value` 初始为
  `no data`。

### 位读取语义与边界

- `wait_for_level` 用 `esp_timer_get_time`
  累计超时；主机拉低后 `usleep(30)`
  再切换为输入；起始等低与等高窗口
  均为 200 us，超时即返回失败。
- 每位先等低再测高脉冲宽度，`high_us >
  50` 判 1；`data` 以 `<< 1 | bit` 逐位
  组装，`data[0..3]` 为整数/小数湿度与
  温度，`data[4]` 为校验和，校验和用
  `uint8_t` 求和（溢出回绕）。失败时
  `last_value` 不更新。
- `sample_task` 先设上拉再循环采样；
  通知只在 `subscribed` 且 `conn_handle`
  有效时发送；`ble_gatts_notify_custom`
  失败只打印警告。`last_value` 缓冲
  32 字节，`snprintf` 截断后仍可读。
  `gap_event` 的 `BLE_GAP_EVENT_CONNECT`
  失败时重新广播；`BLE_GAP_EVENT_DISCONNECT`
  复位 `subscribed` 后重新广播。

### 启动与广播语义与边界

- `app_main` 先处理 NVS（两类错误
  时擦除后重试），再初始化 NimBLE、
  设置 GAP 设备名、注册 GATT 服务，
  任一步失败返回；之后才创建
  `sample_task`（栈 4096、优先级 5）。
- `start_advertising` 的广播数据
  标志为 `DISC_GEN | BREDR_UNSUP`，
  名称取 `CONFIG_DHT11_BLE_DEVICE_NAME`，
  扫描响应间隔 500 ms；参数为
  UND/GEN、间隔 500–510 ms、
  `BLE_HS_FOREVER`。任一设置失败
  只打印错误并返回，不重试。
- `chr_access` 只处理
  `BLE_GATT_ACCESS_OP_READ_CHR`，
  `os_mbuf_append` 失败返回
  `BLE_ATT_ERR_INSUFFICIENT_RES`，
  其余操作返回 `BLE_ATT_ERR_UNLIKELY`。
- `sample_task` 以 `data[0] + data[1] / 10.0f`
  与 `data[2] + data[3] / 10.0f` 组装
  湿度与温度；通知仅在 `om` 非空
  且已订阅、连接有效时发送。
  `BLE_GAP_EVENT_SUBSCRIBE` 只在
  `attr_handle` 等于特征值句柄时
  更新 `subscribed`。

### 采样与发布语义与边界

- `dht11_read` 的 `data` 在
  `sample_task` 中以 `uint8_t data[5]`
  预置零值；40 位逐位以 `<< 1 | bit`
  组装。`wait_for_level` 的
  `start` 以 `esp_timer_get_time`
  取值，`timeout_us` 为 200。
- `sample_task` 的 `humidity` 与
  `temp` 以 `float` 计算；`snprintf`
  的格式为 `hum=%.1f,temp=%.1f`，
  缓冲 32 字节。`ble_hs_mbuf_from_flat`
  失败时（`om` 为 `NULL`）不发送；
  `ble_gatts_notify_custom` 失败只
  打印警告。
- `gap_event` 的 `BLE_GAP_EVENT_CONNECT`
  失败打印状态后重新广播；成功时
  保存 `conn_handle`。`BLE_GAP_EVENT_ADV_COMPLETE`
  重新广播。`chr_val_handle`、
  `own_addr_type` 与 `conn_handle`
  为静态全局变量。

## 接线
| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| DHT11 DATA | GPIO 4 | `CONFIG_DHT11_GPIO` |
| DHT11 VCC | 3.3 V | — |
| DHT11 GND | GND | — |

DHT11 数据线默认上拉。采样周期默认 2000 ms，可用
`CONFIG_DHT11_SAMPLE_INTERVAL_MS` 修改；设备名默认
`lane-esp32-dht11`，可用 `CONFIG_DHT11_BLE_DEVICE_NAME` 修改。

### 引脚冲突提示

数据线只用一个 GPIO；若板上已有占用，
改 `CONFIG_DHT11_GPIO` 后重新构建。

## 预期行为

烧录后串口每 2 秒打印一次，例如：

```text
I (xxx) dht11_ble: DHT11 GPIO 4: humidity 45.0%, temp 24.0 C
```

BLE 扫描工具能看到 `lane-esp32-dht11` 广播；连接后读取特征
0x5678 返回最近采样文本（如 `hum=45.0,temp=24.0`），订阅通知
后每 2 秒收到一次通知。

### 预期输出示例

```text
DHT11 BLE ready: GPIO 4, every 2000 ms
Advertising started as "lane-esp32-dht11"
Connected, conn_handle 1
Subscribe notify=1
DHT11 GPIO 4: humidity 45.0%, temp 24.0 C
```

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

### 验证要点

- 串口每 2 秒打印一次读数；失败打印
  `DHT11 read failed`。
- Read 返回最近一次采样文本；订阅后每
  2 秒收到通知。
- 断开后重新广播；连接失败也重新广播。

## 状态

构建 VERIFIED（Round 6）。硬件读数与 BLE 通知未烧录验证，
记 INCONCLUSIVE，未运行的验证明说未运行。

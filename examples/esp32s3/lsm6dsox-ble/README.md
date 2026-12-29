# lsm6dsox-ble — ESP32-S3

## 目的

演示 LSM6DSOX 可穿戴 IMU 经 I2C 读取并以 BLE GATT 通知发布姿态。

## 原理

I2C 读 WHO_AM_I（0x0F，应为 0x70），配置 CTRL1-4
开启加速度与陀螺。采样任务读 12 字节加速度/陀螺，
用 Madgwick 姿态滤波积分四元数并换算 Roll/Pitch/Yaw；
再用 CRC-16（多项式 0xA001）校验姿态载荷。BLE 用
NimBLE：服务 UUID 0x1234、特征 UUID 0x5678，
Read + Notify，订阅后每 100 ms 发送一次。

### 关键参数与调优

- CTRL1（0x10）写 0x40、CTRL2（0x11）写 0x40、
  CTRL3（0x12）写 0x04、CTRL4（0x13）写 0x20，
  开启加速度与陀螺；数据从 OUTX_L（0x28）起
  连读 12 字节，低字节在先。
- 加速度与陀螺量程标度均为 0.000122；
  `madgwick_update` 先归一化加速度，再以
  `dt = CONFIG_LSM6DSOX_SAMPLE_INTERVAL_MS / 1000`
  积分四元数并归一化；Roll/Pitch/Yaw 由
  四元数公式换算（弧度转度用 57.29578）。
- 载荷为 5 字节：roll/pitch/yaw 的整数度与
  roll/pitch 的百分之度，CRC-16（初值 0xFFFF、
  多项式 0xA001）随 `last_value` 字符串一同
  打印与通知。
- BLE 广播间隔 500 ms（`BLE_GAP_ADV_ITVL_MS(500)`），
  订阅后才发送通知；`CONFIG_LSM6DSOX_SAMPLE_INTERVAL_MS`
  同时决定 Madgwick 的 `dt` 与通知节律——改小
  采样间隔时四元数积分会更频繁，姿态漂移
  特征随之变化。
- INT1（GPIO 10）只配置为输入，本实例不做
  中断触发采样；采样完全由任务周期驱动。

### 寄存器表

| 寄存器 | 用途 |
| --- | --- |
| 0x0F | WHO_AM_I（期望 0x70） |
| 0x10 / 0x11 / 0x12 / 0x13 | CTRL1–CTRL4（0x40 / 0x40 / 0x04 / 0x20） |
| 0x28 | OUTX_L 起连读 12 字节（加速度 + 陀螺，低字节在先） |

| 参数 | 默认 | 范围 |
| --- | --- | --- |
| `CONFIG_LSM6DSOX_I2C_ADDR` | 68 (0x44) | 64–79 |
| `CONFIG_LSM6DSOX_I2C_FREQUENCY_HZ` | 400000 | 10000–400000 |
| `CONFIG_LSM6DSOX_SAMPLE_INTERVAL_MS` | 100 | 10–1000 |
| 超时 | 1000 ms | I2C 超时 |

### 故障排查

- WHO_AM_I 不是 0x70：查 I2C 地址（应为 0x44）
  与 SDA/SCL 接线；400 kHz 时先降到 100 kHz
  排除时序问题。
- 姿态不随转动变化：确认采样任务在运行且
  CTRL1/CTRL2 已写 0x40；静止时 roll/pitch
  应接近 0，yaw 漂移是四元数积分的正常
  特征。
- BLE 看不到通知：先确认已订阅特征 0x5678，
  未订阅时 `subscribed` 为 false；断开后
  广播会重启，连接状态须重新建立。
- 读数跳变：降低 `CONFIG_LSM6DSOX_I2C_FREQUENCY_HZ`
  或增大采样间隔，排除 I2C 噪声与 `dt`
  不匹配。

### 姿态与载荷语义与边界

- `madgwick_update` 只归一化加速度并用陀螺
  积分四元数，不做加速度/磁力计的姿态
  校正；`norm < 1e-6f` 时直接返回，四元数
  保持不变；归一化后若 `n <= 1e-6f` 跳过。
  `dt` 在 `sample_task` 中一次性算好，
  不随实际任务耗时变化。
- 载荷 5 字节把 `roll`/`pitch`/`yaw` 与
  `roll * 100`/`pitch * 100` 直接转
  `uint8_t`，负值与超过 255 的角度会
  截断/回绕；CRC-16 只校验这 5 字节，
  `last_value` 字符串不含 CRC 字段的
  校验范围之外数据。读失败打印
  `LSM6DSOX read failed` 并跳过本轮，
  四元数保持上一状态。
- BLE 通知只在 `subscribed` 为真且
  `conn_handle` 有效时发送；连接失败或
  断开时 `start_advertising` 重新广播，
  `subscribed` 复位为 `false`。`last_value`
  初始为 `no data`；`chr_access` 只处理
  `BLE_GATT_ACCESS_OP_READ_CHR`，其余
  操作返回 `BLE_ATT_ERR_UNLIKELY`。

### 启动与采样语义与边界

- `app_main` 先处理 NVS（`ESP_ERR_NVS_NO_FREE_PAGES`
  或 `ESP_ERR_NVS_NEW_VERSION_FOUND` 时
  `nvs_flash_erase` 后重试），再初始化
  NimBLE 与 GATT，随后创建 I2C 总线并
  设 INT 为输入；每一步失败直接返回。
- WHO_AM_I 与 CTRL1–CTRL4 写均用
  `ESP_ERROR_CHECK`，失败即中止；
  `sample_task` 以栈 4096、优先 5
  创建，`dt` 一次算好为
  `CONFIG_LSM6DSOX_SAMPLE_INTERVAL_MS /
  1000.0f`。
- `reg_read`/`reg_write` 超时统一为
  `TIMEOUT_MS / portTICK_PERIOD_MS`（1000 ms）；
  `sample_task` 读失败只打印
  `LSM6DSOX read failed` 并 `continue`，
  四元数保持上一状态；`crc16` 初值
  0xFFFF、逐字节按位处理。

### 总线与采样语义与边界

- `app_main` 先处理 NVS（两类错误
  时擦除后重试），再初始化 NimBLE、
  设置 GAP 设备名、注册 GATT 服务，
  任一步失败返回；之后才建 I2C
  总线（`I2C_NUM_0`、`glitch_ignore_cnt`
  7、内部上拉）并设 INT 为输入。
- `reg_read` 先发 1 字节寄存器地址
  再读 `len` 字节；`reg_write` 发
  2 字节；超时均为 `TIMEOUT_MS`
  （1000 ms）除以 `portTICK_PERIOD_MS`。
  `dev_handle` 为静态全局变量。
  `sample_task` 的 `q[4]` 初值
  `{1.0f, 0.0f, 0.0f, 0.0f}`，`dt`
  一次算好；读失败时 `vTaskDelay`
  后 `continue`，`q` 保持上一状态。
- `madgwick_update` 以
  `gx * 0.0174533f` 等把陀螺换算为
  弧度；`q` 归一化条件为 `n > 1e-6f`。
  `roll`/`pitch`/`yaw` 以
  `57.29578f` 转为度；`payload[5]`
  直接把角度与 `roll * 100.0f` /
  `pitch * 100.0f` 转为 `uint8_t`。
  `last_value` 缓冲 64 字节。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| LSM6DSOX VCC | 3.3 V | — |
| LSM6DSOX GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_LSM6DSOX_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_LSM6DSOX_SCL_GPIO` |
| INT1 | GPIO 10 | `CONFIG_LSM6DSOX_INT_GPIO`（可选） |
| I2C 地址 | 0x44 | `CONFIG_LSM6DSOX_I2C_ADDR` |

I2C 频率默认 400000 Hz，采样间隔默认 100 ms。
地址为 7 位 0x44（十进制 68）；模块引脚
定义须与板上标注一致。

### 引脚冲突提示

默认 SDA/SCL 为 GPIO 8/9，INT1 为 GPIO 10；
若板上已有占用，改 `CONFIG_LSM6DSOX_*_GPIO`
后重新构建。总线内部上拉已启用。

## 预期行为

烧录后串口每 100 ms 打印一次，例如：

```text
I (xxx) lsm6dsox_ble: roll=0.2,pitch=-0.1,yaw=0.0,crc=1234
```

BLE 扫描工具能看到 `lane-esp32-lsm6dsox` 广播；连接后
读取特征 0x5678 或订阅通知。

### 预期输出示例

```text
WHO_AM_I=0x70 (expect 0x70), addr 0x44
Advertising started as "lane-esp32-lsm6dsox"
LSM6DSOX BLE ready: every 100 ms
roll=0.2,pitch=-0.1,yaw=0.0,crc=1234
```

## 构建

```bash
cd examples/esp32s3/lsm6dsox-ble
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认 WHO_AM_I、姿态读数周期与 BLE 通知。
BLE 通知未订阅时不发送，验证须先订阅。

### 验证要点

- 启动行确认 WHO_AM_I 0x70；每 100 ms
  打印姿态与 CRC。
- 订阅后才发通知；断开后重新广播。

## 状态

构建 VERIFIED（Round 11；Round 14 仅深化文档）。
硬件读数与 BLE 通知未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。

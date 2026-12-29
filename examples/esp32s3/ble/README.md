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

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_BLE_DEVICE_NAME` | `lane-esp32-ble` | 广播与 GAP 设备名 |
| 服务 UUID / 特征 UUID | 0x1234 / 0x5678 | 16 位 UUID；在 `main/main.c` 中 |
| 广播间隔 | 500–510 ms | `itvl_min`/`itvl_max` |
| 特征标志 | `BLE_GATT_CHR_F_READ` | 只读；无 Notify |
| 特征值 | `"lane-esp32"` | `chr_access` 返回固定字符串 |

`start_advertising` 设置广播数据（名称、appearance
0x0200、LE peripheral 角色）与扫描响应（设备地址、
500 ms 间隔），以 `BLE_HS_FOREVER` 启动。`on_stack_sync`
确保地址、推断地址类型、打印设备地址后启动广播；
`on_stack_reset` 只打印原因。

### 故障排查

- 广播未出现：确认 NVS 与 NimBLE
  初始化成功；`Failed to start advertising`
  时查地址推断。
- 特征读不到：特征只读；确认 UUID
  0x5678 与服务 0x1234；返回值固定
  为 `"lane-esp32"`。
- 无 Notify：本实例只支持 Read；
  订阅无意义。

### 广播与特征语义与边界

- `chr_access` 只处理
  `BLE_GATT_ACCESS_OP_READ_CHR`，返回固定
  字符串 `"lane-esp32"`（不随配置变化）；
  其余操作返回 `BLE_ATT_ERR_UNLIKELY`。
  特征标志只含 `BLE_GATT_CHR_F_READ`，
  无 Notify 或写。
- `start_advertising` 用
  `ble_svc_gap_device_name()`，为空时回退
  `CONFIG_BLE_DEVICE_NAME`；广播数据含
  appearance 0x0200 与 LE peripheral 角色，
  扫描响应含设备地址与 500 ms 间隔。
  `adv_params` 的 `itvl_min` 500 ms、
  `itvl_max` 510 ms，连接模式为
  `BLE_GAP_CONN_MODE_UND`、发现模式为
  `BLE_GAP_DISC_MODE_GEN`，持续时间为
  `BLE_HS_FOREVER`，且不注册连接事件
  回调（`NULL`），连接与断开不处理。
- `on_stack_sync` 先 `ble_hs_util_ensure_addr`、
  再 `ble_hs_id_infer_auto` 与
  `ble_hs_id_copy_addr`，任一步失败直接
  返回；`on_stack_reset` 只打印原因。
  NVS 初始化失败时若为 `ESP_ERR_NVS_NO_FREE_PAGES`
  或 `ESP_ERR_NVS_NEW_VERSION_FOUND` 则
  先擦除再重试；`gatt_register_cb` 的默认
  分支 `assert(0)`。

### 初始化与回调语义与边界

- `app_main` 先处理 NVS（`ESP_ERR_NVS_NO_FREE_PAGES`
  或 `ESP_ERR_NVS_NEW_VERSION_FOUND` 时
  `nvs_flash_erase` 后重试），再 `nimble_port_init`、
  `ble_svc_gap_init` 与设备名设置、`ble_svc_gatt_init`
  与 `ble_gatts_add_svcs`；每一步失败直接
  `nimble_port_deinit` 后返回。
- `ble_hs_cfg` 注册 `reset_cb`、`sync_cb`、
  `gatts_register_cb` 与 `store_status_cb`，
  再 `ble_store_config_init` 与
  `nimble_port_freertos_init(nimble_host_task)`；
  `nimble_host_task` 先打印 `NimBLE host task
  started` 再 `nimble_port_run`。
- `gatt_register_cb` 处理 `BLE_GATT_REGISTER_OP_SVC`
  与 `BLE_GATT_REGISTER_OP_CHR`，默认分支
  `assert(0)`；`chr_access` 只处理
  `BLE_GATT_ACCESS_OP_READ_CHR`，其余操作
  返回 `BLE_ATT_ERR_UNLIKELY`。

### 广播配置与边界

- `start_advertising` 的 `adv_fields`
  与 `rsp_fields` 均以 `{0}` 初始化，
  `adv_fields.flags` 为
  `BLE_HS_ADV_F_DISC_GEN |
  BLE_HS_ADV_F_BREDR_UNSUP`；
  `tx_pwr_lvl` 为
  `BLE_HS_ADV_TX_PWR_LVL_AUTO`。
  `appearance` 为
  `BLE_GAP_APPEARANCE_GENERIC_TAG`（0x0200），
  `le_role` 为
  `BLE_GAP_LE_ROLE_PERIPHERAL`（0x00）。
- `rsp_fields` 的 `device_addr` 取
  `addr_val`、`device_addr_type` 取
  `own_addr_type`；`adv_params` 的
  `conn_mode` 为 `BLE_GAP_CONN_MODE_UND`、
  `disc_mode` 为 `BLE_GAP_DISC_MODE_GEN`。
  `ble_gap_adv_start` 的回调参数均为
  `NULL`，不处理连接事件。
- `on_stack_sync` 的三步 `rc` 检查
  均直接返回；`addr_val[6]` 为静态
  全局数组，`own_addr_type` 初值 0。
  `gatt_register_cb` 的
  `BLE_GATT_REGISTER_OP_DSC` 分支
  只打印日志，默认分支 `assert(0)`。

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

### 接线要点

- 不需要外接器件；BLE 扫描工具
  即可看到广播。

## 预期行为

烧录后,串口打印设备地址和广播启动,例如:

```text
I (xxx) ble_gatt: Device address: XX:XX:XX:XX:XX:XX
I (xxx) ble_gatt: Advertising started as "lane-esp32-ble"
```

连接后读取特征 0x5678 应返回 `"lane-esp32"`。

### 预期输出示例

```text
NimBLE host task started
Device address: 12:34:56:78:9A:BC
Advertising started as "lane-esp32-ble"
BLE GATT server ready; advertising "lane-esp32-ble"
```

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

### 验证要点

- 启动行确认设备地址与广播；
  连接后读特征 0x5678 返回
  `"lane-esp32"`。

## 状态

构建 VERIFIED(Round 4)。广播与特征读取未烧录验证,记
INCONCLUSIVE,未运行的验证明说未运行。

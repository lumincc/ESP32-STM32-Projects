# fido2-key

> 学习性质的 CTAP 传输层练习，**不是**认证产品：不持有真实
> 密钥、不做注册/签名、不经过 FIDO 认证。不要用它保护真实
> 账户。

## 目的

实现 CTAP 2.1 over USB HID 的传输层（CTAPHID）帧处理：
64 字节报告头解析、INIT 协商、PING、WRAP 封装、长消息
续传重组与状态错误，以及最小的 CBOR 解码/编码与
`authenticatorGetInfo` 响应。主机侧没有 USB HID 设备栈
时，用控制台直接喂入原始报告来练习这层协议。

## 原理

- 报告固定 64 字节：头 7 字节（CID 小端 4 字节、命令 1
  字节、参数小端 2 字节），载荷 57 字节。首包参数为载荷
  总长度；超过 57 字节时后续包用命令 `0x80`（续传）+
  序号（0 起），按序重组到 `FIDO2_KEY_MAX_MSG_SIZE`
  （默认 760）。
- `INIT`（`0x03`）必须用广播 CID `0xFFFFFFFF`，参数为
  请求的通道 ID；响应回带该 CID、BCD 版本 `0x0200` 与
  载荷（协议版本 `0x02` = FIDO_2_1、最大消息长度、CBOR
  版本 `0x00`）。建立通道后其他命令必须使用该 CID，
  否则回 `STATUS` 错误 `INVALID_CID`（`0x01`）。
- `PING`（`0x01`）原样回显载荷；`WRAP`（`0x06`）首字节
  为封装的 CTAP2 命令，响应同样以命令字节开头；
  `KEEPALIVE`（`0x0B`）只记录不响应；`CANCEL`（`0x11`）
  清除正在重组的消息；未知命令回 `STATUS` 的
  `INVALID_CMD`（`0x02`），序号错误回 `INVALID_SEQ`
  （`0x05`），超长回 `INVALID_LEN`（`0x04`）。
- CTAP2 派发：`authenticatorGetInfo`（`0x02`）返回 CBOR
  映射（versions `FIDO_2_0`/`FIDO_2_1`、空 extensions、
  全零 aaguid、options `up=true, rk=false, uv=false`、
  maxMsgSize）；其余命令返回单字节错误
  `CTAP2_ERR_INVALID_COMMAND`（`0x11`），CBOR 解析失败
  返回 `CTAP2_ERR_INVALID_CBOR`（`0x12`）。
- 入口为 USB-Serial-JTAG 控制台命令 `ctaphid <hex>`，
  接受一个 64 字节报告的十六进制串并打印回应的十六进制
  报告；启动时自检自动喂入 INIT/PING/WRAP getInfo 并
  校验响应。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| USB-Serial-JTAG | GPIO 19 / GPIO 20 | ESP32-S3 原生 USB 口，控制台共用 |

无外设接线。本实例不枚举为 USB HID 设备（见状态）。

## 预期行为

- 启动打印 `selftest: PASS`（INIT 响应 CID/BCD 版本、
  PING 回显、WRAP getInfo 响应头校验），然后出现
  `fido2>` 提示符。
- `ctaphid ffffffff034433000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000`（INIT，请求 CID `0x3344`）后打印
  `tx:` 开头的 INIT 响应；再用该 CID 发 PING 收到原样
  回显；发 WRAP getInfo 收到以 `02 a5` 开头的 CBOR
  响应。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/fido2-key
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

观察启动自检打印 `selftest: PASS`，再用 `ctaphid`
命令手工喂入 INIT/PING/WRAP 报告。硬件未在自动化
会话中烧录与观察，行为状态为 `INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`fido2-key.bin` 0x39aa0 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 降级说明：本地 ESP-IDF v5.5.6 无 USB HID 设备栈
  （`components/usb/` 仅 Host 库，`esp_hid` 仅 BLE/BT/
  NimBLE 传输），参考实现依赖 registry 组件
  `espressif/esp_tinyusb`，未 vendored。故本实例为
  **CTAP 基础帧处理版**：不枚举为 USB 设备，协议引擎
  经控制台喂入原始报告验证；未实现注册、断言、PIN、
  凭据存储与任何密钥操作。

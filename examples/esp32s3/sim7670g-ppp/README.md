# sim7670g-ppp

## 目的

经 UART 驱动 SIMCom SIM7670G 4G 模块：先完成
AT 初始化，再以 `ATD` 拨号建立 PDP/PPP 会话，
由 lwIP 内置的 PPPoS（PPP over Serial）为标准
网络栈提供一个 IPv4 接口。引脚与参数全部可配，
不绑定任何厂商开发板。

## 原理

- UART1（TX/RX 由 `SIM7670G_UART_TX_GPIO` /
  `SIM7670G_UART_RX_GPIO` 配置，默认 17/16，
  波特率 `SIM7670G_UART_BAUD` 默认 115200，8N1，
  无流控）由 `uart_init` 初始化；RX 缓冲 2048
  字节，TX 缓冲 1024 字节。
- AT 层是小状态机：`at_send` 发命令后逐行收集
  响应，直到出现 `OK`（或拨号时的 `CONNECT`）或
  `ERROR` / `NO CARRIER` / `BUSY` / 超时；
  每条响应行都打印。超时为
  `SIM7670G_AT_TIMEOUT_MS`（默认 2000 ms），
  拨号超时为其 5 倍且不低于 10000 ms。
- AT 初始化序列（按序执行，失败则放弃本轮并
  等待 5 s 后重来，`AT+CGATT=1` 最多重试 3 次）：
  1. `AT` — 链路自检；
  2. `ATE0` — 关闭回显；
  3. `AT+CMEE=1` — 扩展错误码；
  4. `AT+CGDCONT=1,"IP","<APN>"` — 用
     `SIM7670G_APN`（默认 `internet`）编程
     PDP 上下文（CID 1），拨号时使用该 APN；
  5. `AT+CSQ` — 读信号强度（响应行打印）；
  6. `AT+COPS?` — 读当前运营商（响应行打印）；
  7. `AT+CGATT=1` — 附着分组域（attach）。
- 拨号参数：`ATD<SIM7670G_DIAL_STRING>`，默认
  拨号串 `*99***1#`。拨号成功
  后等待 500 ms，让模块从命令模式切入 PPP 帧
  模式，再启动 lwIP 侧会话。
- PPPoS 会话：`pppos_create`（静态 `struct netif`，
  由其内部 `ppp_new` 注册 netif，不再调用
  `netif_add`），随后 `ppp_connect(pcb, 0)`。
  `SIM7670G_PPP_USER` 非空时以 PAP
  （`PPAUTHTYPE_PAP`）调用 `ppp_set_auth`，
  用户名与 `SIM7670G_PPP_PASSWORD` 一起传入；
  用户名为空时不做 PPP 认证。已启用 peer DNS
  （`ppp_set_usepeerdns`）。
- 字节通道：`uart_rx_task` 持续读 UART1 并经
  `pppos_input_tcpip` 送入 lwIP；出站 PPP 字节由
  输出回调 `pppos_output_cb` 写回 UART1 并返回
  写入字节数。链路状态回调在链路建立时从
  `pcb->netif` 读出并打印分配到的 IPv4 地址，
  断开时记录错误码；阶段回调打印 PPP 阶段名。
  链路断开后管理器任务停止 RX 任务，等待 5 s，
  从 AT 初始化重新走一遍拨号流程。
- `SIM7670G_PWRKEY_GPIO`（默认 `-1`）大于等于 0
  时，启动阶段先把该引脚拉低 1 s 再释放，作为
  模块电源键脉冲；`-1` 表示不控制电源键。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| UART1 TX → SIM7670G RX | GPIO 17 | `SIM7670G_UART_TX_GPIO` |
| UART1 RX ← SIM7670G TX | GPIO 16 | `SIM7670G_UART_RX_GPIO` |
| PWRKEY（可选） | 无（默认 `-1`） | `SIM7670G_PWRKEY_GPIO` |
| 地 | GND | — |

器件：SIMCom SIM7670G 4G 模块（通用模块，
不绑定特定开发板）。模块供电与地与开发板共地，
UART 电平为 3.3 V TTL；模块需单独供电并满足
其峰值电流要求，开发板 3.3 V 引脚不要直接给
模块供电。

## 预期行为

- 启动打印 `SIM7670G PPP manager started`；
  AT 阶段逐行打印 `> <命令>` 与 `< <响应行>`，
  随后打印 `dialing *99***1# (APN internet, ...)`。
- 链路建立后打印 `PPP phase RUNNING` 与
  `PPP link up, IPv4 <地址>`，IPv4 地址由运营商
  分配。
- 链路断开时打印 `PPP link down (err <码>)` 与
  `redialing after link down`，随后重新执行 AT
  初始化与拨号。
- 拨号或 AT 失败时打印对应错误行，5 s 后重试。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/sim7670g-ppp
idf.py fullclean
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

接好 SIM7670G（已插 SIM 卡、已上电）后观察
串口监视器：AT 初始化序列应逐条返回 `OK`，
拨号后应出现 `PPP link up, IPv4 <地址>`。
烧录由操作者执行；本次未烧录、未上板观察。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean`
  后重建 0 个 `warning:`，`sim7670g-ppp.bin`
  0x57880 字节，359296 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察，
  未验证真实拨号与地址分配）。
- 实现为独立重写，未复制参考仓库代码；仅使用
  lwIP 内置 PPPoS，不依赖 `esp_modem` 组件
  （ESP-IDF 5.5.6 内无此组件）。

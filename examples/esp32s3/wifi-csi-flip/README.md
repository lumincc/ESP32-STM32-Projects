# WiFi CSI Flip

## 目的

诊断 ESP32-S3 在 2.4 GHz Wi-Fi 链路上的信道状态信息（CSI）符号翻转率。设备作为站点加入目标网络，向网关发送 ICMP ping，并在固定时间窗口内统计 CSI 样本中前 8 个子载波 I 分量符号的变化次数，通过串口输出翻转率报告。范围仅限串口报告，不包含 WebUSB 浏览器烧录流程。

## 原理

CSI 回调收到每个样本的原始字节缓冲，取前 8 对 I/Q 中的 I 分量符号（`I > 0` 为 1，否则为 0）。与上一样本的符号向量逐位比较，不同位置计为一次翻转。窗口内累计样本数与翻转数，归一化翻转率 = 翻转数 /（样本数 × 8）。翻转率低于 0.05 判定为信号稳定，否则判定为信号翻转。ping 仅用于在窗口内持续激励链路流量，窗口时长是采集的权威边界，ping 会话按配置的间隔重复直至窗口结束。

## 接线

仅需 USB 数据线连接 ESP32-S3 开发板与主机。Wi-Fi 为无线连接，目标网络需为 2.4 GHz。串口日志在默认串口输出。

## 预期行为

启动后打印就绪行（含 SSID、窗口秒数、ping 次数与间隔）。SSID 为空时打印警告并空闲等待。连接成功后打印网关地址，等待连接期间每 500 ms 打印一次等待日志。每个窗口结束后打印一条 `CSI report` 行和一条判定行（`signal stable` 或 `signal flipping detected`），随后开始下一个窗口。断线后 2 秒自动重连。

## 构建

```sh
. ~/esp/esp-idf/export.sh
cd examples/esp32s3/wifi-csi-flip
idf.py set-target esp32s3
idf.py menuconfig   # 配置 WiFi CSI Flip Configuration 中的 SSID、密码、窗口与 ping 参数
idf.py build
```

## 烧录与验证

```sh
idf.py -p /dev/ttyUSB0 flash monitor
```

烧录后应看到就绪行、网关地址、逐条 ping 回复 RTT，以及每个窗口的 `CSI report` 与判定行。

## 状态

硬件验证：INCONCLUSIVE（本地无已确认的路由器与凭据，未烧录、未监测）。构建验证：VERIFIED，`idf.py fullclean && idf.py build` 退出码 0，`warning:` 计数 0，`wifi-csi-flip.bin` 大小 755472 字节（0xb8710）。

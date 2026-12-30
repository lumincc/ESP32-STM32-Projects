# tools/ — 烧录 / 串口验证脚本

供操作者使用。**自动化会话不烧录、不复位板子**：所有烧录脚本默认
`dry-run`，只打印将执行的命令；只有显式 `--flash`（或 `--monitor`）
才真正操作串口 / 烧录。真实烧录与复位由操作者执行。

## 所需工具

| 脚本 | 工具 |
| --- | --- |
| `esp32-flash.sh` | ESP-IDF（`~/esp/esp-idf`，脚本先 `source export.sh`）；`idf.py` 或 `esptool.py` / `esptool` |
| `esp32-monitor.sh` | ESP-IDF（`idf.py monitor`）；无 `idf.py` 时退回 pyserial 读取 |
| `stm32-flash.sh` | `openocd` 或 `st-flash`（二者之一）；工具缺失时 `--flash` 明确报错退出 |
| `serial-echo-check.py` | Python 3 + pyserial |
| `ble-scan.py` | `bluetoothctl`（蓝牙适配器）；无适配器时 `--scan` 明确报错退出 |
| `i2c-probe.sh` | `i2cdetect`（Linux i2c 总线） |
| `wifi-scan.sh` | `iw`（Linux 无线接口）；实际扫描需 root / 特权 |
| `spi-frame-check.py` | Python 3（仅校验捕获文件帧形状，不触硬件） |
| `adc-sample.py` | Python 3 + pyserial（从串口输出收集 ADC 采样） |
| `usb-hid-enumerate.py` | Python 3（读 `/sys/bus/usb/devices`，无需 `lsusb`） |
| `lora-frame-check.py` | Python 3（仅校验捕获文件帧形状，不触硬件） |
| `i2s-selftest.py` | Python 3 + pyserial（解析串口自验证日志） |
| `udp-audio-check.py` | Python 3（宿主 UDP 监听，不触硬件） |
| `nmea-parse.py` | Python 3 + pyserial（解析 NMEA 校验和与句型） |
| `uc1609-frame-check.py` | Python 3（仅校验捕获文件帧形状，不触硬件） |
| `menu-button-check.py` | Python 3 + pyserial（解析 MENU 页/模式切换日志） |
| `hub75-frame-check.py` | Python 3（仅校验捕获文件帧形状，不触硬件） |
| `dht22-timing-check.py` | Python 3（校验 DHT22 脉冲时序捕获） |
| `usb-audio-enumerate.py` | Python 3（读 `/sys/bus/usb/devices`，无需 `lsusb`） |
| `rgbw-compare.py` | Python 3（解析串口 RGBW 日志并与参考值对比） |
| `epaper-frame-check.py` | Python 3（仅校验捕获文件帧形状，不触硬件） |
| `uwb-range-check.py` | Python 3 + pyserial（解析 UWB 测距串口日志） |
| `can-frame-check.py` | Python 3（校验捕获的经典 CAN 帧形状） |
| `st7789-frame-check.py` | Python 3（仅校验捕获文件帧形状，不触硬件） |
| `ov3660-frame-check.py` | Python 3（校验 MJPEG 帧标记） |
| `ili9163c-frame-check.py` | Python 3（仅校验捕获文件帧形状，不触硬件） |
| `lsm6dsox-frame-check.py` | Python 3（校验 CRC-16 通知帧） |
| `foc-hall-check.py` | Python 3 + pyserial（解析 FOC 三环速率日志） |
| `bme68x-check.py` | Python 3 + pyserial（解析 BME68x 环境读数） |
| `gray-track-check.py` | Python 3 + pyserial（解析灰度循迹状态日志） |
| `ds18b20-check.py` | Python 3 + pyserial（解析 DS18B20 一线温度） |
| `hcsr04-check.py` | Python 3 + pyserial（解析 HC-SR04 距离） |
| `bh1750-check.py` | Python 3 + pyserial（解析 BH1750 光强） |
| `ina219-check.py` | Python 3 + pyserial（解析 INA219 电流/电压） |
| `yl69-check.py` | Python 3 + pyserial（解析 YL69 土壤湿度） |
| `ph-check.py` | Python 3 + pyserial（解析 pH 读数） |
| `sw420-check.py` | Python 3 + pyserial（解析 SW-420 触发事件） |
| `stepper-check.py` | Python 3 + pyserial（解析步进电机步数报告） |
| `fan-pwm-check.py` | Python 3 + pyserial（解析风扇 PWM 占空比） |
| `esp8266-check.py` | Python 3 + pyserial（解析 ESP8266 AT OK 响应） |
| `beep-check.py` | Python 3 + pyserial（解析蜂鸣器触发事件） |
| `ld2410c-check.py` | Python 3 + pyserial（解析 LD2410C moving/still 距离） |
| `infrared-check.py` | Python 3 + pyserial（解析红外码） |
| `water-level-check.py` | Python 3 + pyserial（解析水位 ADC） |
| `ws2812b-frame-check.py` | Python 3（仅校验捕获文件帧形状，不触硬件） |
| `light-sensor-check.py` | Python 3 + pyserial（解析光敏 ADC） |
| `timer-check.py` | Python 3 + pyserial（解析定时器周期/计数） |
| `oled-frame-check.py` | Python 3（仅校验捕获文件帧形状，不触硬件） |
| `automation-check.py` | Python 3 + pyserial（解析 GPIO HIGH/LOW 状态） |
| `m24c64-check.py` | Python 3 + pyserial（解析 M24C64 读写偏移） |
| `mqtt-check.py` | Python 3 + pyserial（解析 MQTT 发布） |
| `l293d-check.py` | Python 3 + pyserial（解析 L293D 方向/速度） |
| `seven-segment-check.py` | Python 3 + pyserial（解析七段数码管数字） |
| `lcd-check.py` | Python 3 + pyserial（解析 LCD 字符行） |
| `json-check.py` | Python 3 + pyserial（校验 JSON 对象/数组） |
| `onenet-check.py` | Python 3 + pyserial（解析 OneNET 发布/OK） |
| `modbus-frame-check.py` | Python 3（校验 Modbus RTU 帧 CRC-16） |
| `usart-echo-check.py` | Python 3 + pyserial（解析 USART 回显） |
| `bno055-check.py` | Python 3 + pyserial（解析 BNO055 Euler 姿态） |
| `adc-check.py` | Python 3 + pyserial（解析单通道 ADC 原始采样） |
| `spi-check.py` | Python 3 + pyserial（解析 SPI 发送字节数） |
| `i2c-check.py` | Python 3 + pyserial（解析 I2C 传输地址） |
| `am2320-check.py` | Python 3 + pyserial（解析 AM2320 温湿度） |
| `ws0010-check.py` | Python 3 + pyserial（解析 WS0010/OLED 字符行） |
| `gpio-interrupt-check.py` | Python 3 + pyserial（解析 GPIO 中断事件） |
| `blink-check.py` | Python 3 + pyserial（解析点灯 ON/OFF） |
| `ch348-check.py` | Python 3 + pyserial（解析 CH348 8 路 UART 回显） |
| `uart-echo-it-check.py` | Python 3 + pyserial（解析 UART 中断回显） |
| `spi-dma-check.py` | Python 3 + pyserial（解析 SPI DMA 传输） |
| `pn532-check.py` | Python 3 + pyserial（解析 PN532 卡 UID） |
| `usart-dma-check.py` | Python 3 + pyserial（解析 USART DMA 传输） |
| `usb-numpad-check.py` | Python 3 + pyserial（解析 USB numpad HID 键） |
| `ds18b20-multi-check.py` | Python 3 + pyserial（解析多传感器 DS18B20 ROM） |
| `hcsr04-dma-check.py` | Python 3 + pyserial（解析 HC-SR04 DMA 平均距离） |
| `gamepad-servo-check.py` | Python 3 + pyserial（解析 GAMEPAD HID 报告与 SERVO 角度映射） |
| `flash-eeprom-check.py` | Python 3 + pyserial（解析 Flash 页 EEPROM 模拟写 / 读回） |
| `iperf3-check.py` | Python 3 + pyserial（解析 iperf3 客户端带宽结果） |
| `ctap-frame-check.py` | Python 3 + pyserial（解析 CTAP 2.1 HID 帧） |
| `sds011-check.py` | Python 3 + pyserial（解析 SDS011 PM2.5 / PM10 浓度） |
| `bt-bridge-check.py` | Python 3 + pyserial（解析 BLE→USB HID 桥键 / 鼠标报告） |
| `usb-print-check.py` | Python 3 + pyserial（解析 USB 打印服务器 TCP 9100 转发） |
| `artnet-dmx-check.py` | Python 3 + pyserial（解析 Art-Net 宇宙与 DMX512 帧） |
| `obd-kline-check.py` | Python 3 + pyserial（解析 OBD-II K-Line PID / DTC） |
| `uprint-check.py` | Python 3 + pyserial（解析 µprint G-code / M73 进度） |
| `bms-can-check.py` | Python 3 + pyserial（解析 BMS CSV 行与 CAN 0x300 帧） |
| `mi-remote-check.py` | Python 3 + pyserial（解析 BLE 遥控器 HID 键 / 光标报告） |
| `bittorrent-tracker-check.py` | Python 3 + pyserial（解析 BitTorrent announce / peer 报告） |
| `uart-ota-check.py` | Python 3 + pyserial（解析 UART OTA 捕获与 backlog 回放） |
| `wifi-observatory-check.py` | Python 3 + pyserial（解析 Wi-Fi 观测 JSON API 报告） |
| `ppp-dial-check.py` | Python 3 + pyserial（解析 PPP 拨号状态与 IP） |
| `audio-spectrum-check.py` | Python 3 + pyserial（解析音频频谱 bin / 频率 / dB） |
| `usb-kbd-check.py` | Python 3 + pyserial（解析 USB 键盘 HID boot 报告） |
| `max31856-check.py` | Python 3 + pyserial（解析 MAX31856 热电偶 / 冷端温度） |
| `tmag3001-check.py` | Python 3 + pyserial（解析 TMAG3001 磁场分量 X/Y/Z） |
| `ax25-check.py` | Python 3 + pyserial（解析 AX.25 / APRS 数据包 src/dst 呼号与信息域） |
| `motor-monitor-check.py` | Python 3 + pyserial（解析电机振动 FFT 报告：RPM、每转一次分量、基线与健康判定） |
| `cinema-3d-check.py` | Python 3 + pyserial（解析 ILI9341 3D 渲染帧率、分辨率与帧时间） |
| `elv1-check.py` | Python 3 + pyserial（解析 ELV1 电表 telegram：OBIS、值与校验和） |
| `f429-mnist-check.py` | Python 3 + pyserial（解析 STM32F429 MNIST 推理报告：数字、置信度与延迟） |
| `wifi-nat-dns-check.py` | Python 3 + pyserial（解析 Wi-Fi NAT / DNS relay 报告：AP 子网、NAT 状态与 DNS 上游） |
| `ghostlight-check.py` | Python 3 + pyserial（解析 ghostlight 节点心跳 / RS485 帧 / W5500 链路报告） |
| `f429-chars-check.py` | Python 3 + pyserial（解析 STM32F429 手写字符 GRU 推理报告：字母、置信度与延迟） |
| `uac2-host-check.py` | Python 3 + pyserial（解析 UAC2 host 报告：USB 设备枚举、描述符与流状态） |
| `netlink-check.py` | Python 3 + pyserial（解析 NetLink 协议报告：帧有效性、拨号 / 应答状态与 PPP 协商阶段） |
| `wifi-csi-flip-check.py` | Python 3 + pyserial（解析 Wi-Fi CSI 翻转诊断报告：样本数、翻转率与采集窗口） |
| `csi-pose-rx-check.py` | Python 3 + pyserial（解析单板 RX CSI 采集报告：帧大小、子载波数、采样率与串口波特率） |
| `weather-station-check.py` | Python 3 + pyserial（解析 weather-station 串口日志：BME280 温湿度压与 ST7735 显示状态） |
| `mtcnn-core-check.py` | Python 3 + pyserial（解析 MTCNN 级联核心报告：阶段、帧宽高、候选数与候选框坐标） |
| `elv1-sml-check.py` | Python 3 + pyserial（校验 SML 帧：起始/结束序列、CRC16 重算与 OBIS 六组码） |
| `saturn-netlink-check.py` | Python 3 + pyserial（解析 Saturn NetLink 拨号 / 应答报告：拨号字符串、状态与 PPP 协商阶段） |
| `elv1-tlv-check.py` | Python 3 + pyserial（重跑 SML TLV 记录遍历：记录类型、长度编码与 OBIS 组） |
| `elv1-obis-check.py` | Python 3 + pyserial（校验 OBIS 寄存器报告：已知寄存器、名称 / 单位匹配与值范围） |
| `elv1-crc-check.py` | Python 3 + pyserial（校验 CRC16-CCITT 报告：帧长、计算 / 期望 CRC 与 ok/fail 计数） |
| `elv1-frame-check.py` | Python 3 + pyserial（校验 SML 帧边界报告：起始 / 结束标记与帧长） |
| `elv1-rate-check.py` | Python 3 + pyserial（校验 SML telegram 速率限制报告：滑动窗口、telegram 数、速率与丢弃数） |
| `elv1-log-check.py` | Python 3 + pyserial（校验 SML telegram 事件日志报告：时间戳、OBIS 与计数） |
| `elv1-stats-check.py` | Python 3 + pyserial（校验 SML telegram 统计聚合报告：窗口、计数与 OBIS 值 min/max/sum） |
| `elv1-avg-check.py` | Python 3 + pyserial（校验 SML telegram 滚动平均报告：窗口、样本计数与均值） |
| `elv1-peak-check.py` | Python 3 + pyserial（校验 SML telegram 峰值报告：峰值、发生时间戳与 OBIS） |

## esp32-flash.sh

```sh
tools/esp32-flash.sh --port /dev/ttyUSB0 --build-dir build            # dry-run（默认）
tools/esp32-flash.sh --port /dev/ttyUSB0 --build-dir build --flash   # 操作者烧录
```

默认打印 `idf.py -p <port> -b 460800 --build-dir <dir> flash`；无
`idf.py` 时退回 `esptool.py write-flash`，地址 / 文件取自
`<build-dir>/flasher_args.json`。`--chip` 默认 `esp32s3`。

## esp32-monitor.sh

```sh
tools/esp32-monitor.sh --port /dev/ttyUSB0                # dry-run（默认）
tools/esp32-monitor.sh --port /dev/ttyUSB0 --monitor     # 操作者打开串口监视
```

默认打印 `idf.py -p <port> -b 115200 monitor`；无 `idf.py` 时退回
pyserial 逐行读取。

## stm32-flash.sh

```sh
tools/stm32-flash.sh --elf build/firmware.elf              # dry-run（默认）
tools/stm32-flash.sh --elf build/firmware.elf --flash     # 操作者烧录
```

优先 OpenOCD（`interface/stlink.cfg` + `target/<target>.cfg`，
默认 `stm32f4x`），无 OpenOCD 时用 `st-flash write`。`--backend`
可强制 `openocd` / `st-flash`。工具缺失时 dry-run 给警告；
`--flash` 时明确报错并以非零退出。

## serial-echo-check.py

```sh
python3 tools/serial-echo-check.py --port /dev/ttyUSB0 --dry-run
python3 tools/serial-echo-check.py --port /dev/ttyUSB0 --baud 115200
```

向串口发送 `--payload`（默认 `ping`），等待回显并报告 `PASS` /
`FAIL`。退出码：`0` 回显通过，`1` 超时无回显，`2` 端口打不开 /
参数或 pyserial 错误。`--dry-run` 只打印意图，不打开端口。

## ble-scan.py

```sh
python3 tools/ble-scan.py --dry-run                  # 默认：打印扫描命令
python3 tools/ble-scan.py --duration 10             # 实际扫描（只读，不配对/连接）
```

Round 6 的 BLE 实例（`dht11-ble`）验证用：`bluetoothctl scan on`
扫描 `--duration` 秒后打印发现的设备。`--dry-run` 不启动扫描；
无 `bluetoothctl` 时以非零退出。

## i2c-probe.sh

```sh
tools/i2c-probe.sh --bus 0                         # 默认：打印 i2cdetect 命令
tools/i2c-probe.sh --bus 0 --probe                # 实际探测（只读地址扫描）
```

Round 6 的 I2C 实例（`ssd1306-oled` 0x3C/0x3D、`mpu6050`、
`bmp388` 0x76）验证用：`i2cdetect -y <bus>` 打印应答地址。
`--probe` 仅读总线、不写数据；不存在的 `/dev/i2c-<bus>` 以非零退出。
Round 7 的 `dht20`（地址 0x68）可用 `--address 0x68 --probe`：
探测后检查该地址是否应答（present / NOT present）。

## wifi-scan.sh

```sh
tools/wifi-scan.sh --iface wlo1                     # 默认：打印 iw 扫描命令
tools/wifi-scan.sh --iface wlo1 --scan            # 实际扫描（只读，不关联、不改密码）
```

Round 7 的 `wifi-rssi` 验证用：`iw dev <iface> scan` 打印周边 AP
（SSID/BSSID/信号强度）。`--scan` 需 root / 特权（非特权用户返回
`Operation not permitted`）；不存在的接口以非零退出。

## spi-frame-check.py

```sh
python3 tools/spi-frame-check.py --check-mode --dry-run     # 默认：打印预期帧形状
python3 tools/spi-frame-check.py --file capture.hex --check-mode
```

Round 7 的 `pmw3901` 验证用：校验捕获的 SPI 数据帧形状
（默认 12 字节、`--check-mode` 要求首字节 0x00），不触硬件。
退出码：`0` OK、`1` 形状不符、`2` 参数 / 文件错误。

## adc-sample.py

```sh
python3 tools/adc-sample.py --port /dev/ttyUSB0 --dry-run     # 默认：打印采集意图
python3 tools/adc-sample.py --port /dev/ttyUSB0 --duration 5 # 实际从串口收集采样
python3 tools/adc-sample.py --file serial-log.txt            # 离线解析串口日志
```

Round 8 的 `adc-ntc` / `dma-pwm` 验证用：解析含 `ADC ... <整数>`
的串口行，报告采样数与 min/max/mean。退出码：`0` 有采样（PASS）、
`1` 无采样（FAIL）、`2` 端口 / 文件错误。`--dry-run` 不开端口。

## usb-hid-enumerate.py

```sh
python3 tools/usb-hid-enumerate.py --dry-run   # 默认：打印扫描意图
python3 tools/usb-hid-enumerate.py             # 实际枚举 HID 设备（只读 sysfs）
python3 tools/usb-hid-enumerate.py --require   # 无 HID 设备时以 exit 1 报错
```

Round 8 的 `hid-keyboard` 验证用：遍历 `/sys/bus/usb/devices`，
列出 `bInterfaceClass` 为 03 的接口及 vendor/product。无
`lsusb` 时亦可使用；`--dry-run` 不扫描。

## lora-frame-check.py

```sh
python3 tools/lora-frame-check.py --dry-run            # 默认：打印预期帧形状
python3 tools/lora-frame-check.py --file capture.hex   # 校验捕获帧
```

Round 9 的 `lora-sx1262` 验证用：校验捕获的 LoRa 帧形状
（默认 32 字节、首字节魔数 `AA55`），不触射频硬件。
退出码：`0` OK、`1` 形状不符、`2` 参数 / 文件错误。

## i2s-selftest.py

```sh
python3 tools/i2s-selftest.py --dry-run          # 默认：打印自验证预期
python3 tools/i2s-selftest.py --file serial-log.txt
python3 tools/i2s-selftest.py --port /dev/ttyUSB0 --duration 10
```

Round 9 的 `i2s-test` 验证用：解析串口日志中 `I2S ... PASS/FAIL`
行（DOUT 短接 DIN、10 秒窗口）。退出码：`0` PASS、`1` 无 PASS、
`2` 端口 / 文件错误。`--dry-run` 不开端口。

## udp-audio-check.py

```sh
python3 tools/udp-audio-check.py --dry-run                # 默认：打印监听意图
python3 tools/udp-audio-check.py --port 5000 --duration 5 # 宿主监听 UDP
```

Round 9 的 `audio-node` 验证用：宿主监听 UDP 端口，报告包数
与字节数；至少收到 1 个包即 PASS。`--dry-run` 不绑定 socket。

## nmea-parse.py

```sh
python3 tools/nmea-parse.py --file gnss-log.txt --dry-run   # 默认：打印解析意图
python3 tools/nmea-parse.py --file gnss-log.txt            # 离线解析
python3 tools/nmea-parse.py --port /dev/ttyUSB0 --baud 9600 --duration 10
```

Round 10 的 `gnss-neo6m` 验证用：校验 NMEA 句校验和并按句型
计数（GPGGA/GPRMC 等），首条定位句原样打印。退出码：`0` 有
有效句（PASS）、`1` 无有效句（FAIL）、`2` 端口 / 文件错误。

## uc1609-frame-check.py

```sh
python3 tools/uc1609-frame-check.py --dry-run            # 默认：打印预期帧形状
python3 tools/uc1609-frame-check.py --file frame.hex
```

Round 10 的 `uc1609` 验证用：校验 192×64 点阵帧缓冲形状
（192×64/8 = 1536 字节），不触硬件。退出码：`0` OK、`1` 形状
不符、`2` 参数 / 文件错误。

## menu-button-check.py

```sh
python3 tools/menu-button-check.py --file menu-log.txt --dry-run  # 默认：打印检查意图
python3 tools/menu-button-check.py --file menu-log.txt
python3 tools/menu-button-check.py --port /dev/ttyUSB0 --duration 10
```

Round 10 的 `st7735-menu` 验证用：解析 `MENU ... page/mode`
切换行（按钮 GPIO1 切页、开关 GPIO2 切深/浅）。退出码：`0`
有切换（PASS）、`1` 无切换（FAIL）、`2` 端口 / 文件错误。

## hub75-frame-check.py

```sh
python3 tools/hub75-frame-check.py --dry-run            # 默认：打印预期帧形状
python3 tools/hub75-frame-check.py --file frame.hex
```

Round 11 的 `hub75` 验证用：校验 128×64 RGB 帧缓冲形状
（128×64×3 = 24576 字节），不触硬件。退出码：`0` OK、
`1` 形状不符、`2` 参数 / 文件错误。

## dht22-timing-check.py

```sh
python3 tools/dht22-timing-check.py --dry-run          # 默认：打印预期时序形状
python3 tools/dht22-timing-check.py --file capture.txt
```

Round 11 的 `dht22` 验证用：校验 40 脉冲时序捕获（阈值
40 µs 区分 0/1，末字节校验和），并换算湿度/温度。
退出码：`0` OK、`1` 形状/校验和不符、`2` 参数 / 文件错误。

## usb-audio-enumerate.py

```sh
python3 tools/usb-audio-enumerate.py --dry-run   # 默认：打印扫描意图
python3 tools/usb-audio-enumerate.py             # 实际枚举音频设备（只读 sysfs）
python3 tools/usb-audio-enumerate.py --require   # 无音频设备时以 exit 1 报错
```

Round 12 的 `uac2-host` 验证用：遍历 `/sys/bus/usb/devices`，
列出 `bInterfaceClass` 为 01 的接口及 vendor/product。`--dry-run`
不扫描。

## rgbw-compare.py

```sh
python3 tools/rgbw-compare.py --file rgbw-log.txt --dry-run   # 默认：打印对比意图
python3 tools/rgbw-compare.py --file rgbw-log.txt
python3 tools/rgbw-compare.py --file rgbw-log.txt --ref-r 1000 --ref-g 2000 --ref-b 1500 --ref-w 3000 --tolerance 10
```

Round 12 的 `rgbmeter` 验证用：解析串口日志中最后一条
`RGBW R=.. G=.. B=.. W=..`，无参考值时报告读数（PASS），
有参考值时按 `--tolerance` 百分比判定。退出码：`0` PASS、
`1` FAIL、`2` 文件错误。

## epaper-frame-check.py

```sh
python3 tools/epaper-frame-check.py --dry-run            # 默认：打印预期帧形状
python3 tools/epaper-frame-check.py --file frame.hex     # 2.13" V4 250x128
python3 tools/epaper-frame-check.py --file frame.hex --width 200 --height 200  # 1.54" V2
```

Round 12 的 `epaper` 验证用：校验 1-bit 帧缓冲形状
（默认 250×128 = 4000 字节），不触硬件。退出码：`0` OK、
`1` 形状不符、`2` 参数 / 文件错误。

## uwb-range-check.py

```sh
python3 tools/uwb-range-check.py --file uwb-log.txt --dry-run   # 默认：打印检查意图
python3 tools/uwb-range-check.py --file uwb-log.txt
python3 tools/uwb-range-check.py --port /dev/ttyUSB0 --duration 10
```

Round 13 的 `dw3000-uwb` 验证用：解析串口日志中 `UWB ... <距离> m`
行，判定 0..100 m 的合理测距值。退出码：`0` 有合理距离（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## can-frame-check.py

```sh
python3 tools/can-frame-check.py --dry-run        # 默认：打印预期帧形状
python3 tools/can-frame-check.py --file frame.hex # 2 字节 ID（11-bit）+ 长度 + 数据
python3 tools/can-frame-check.py --file frame.hex --id-len 4  # 4 字节 ID（29-bit）
```

Round 13 的 `jk-bms-can` 验证用：校验经典 CAN 帧形状
（ID 范围、长度 ≤ 8、数据长度与声明一致），不触总线。
退出码：`0` OK、`1` 形状不符、`2` 参数 / 文件错误。

## st7789-frame-check.py

```sh
python3 tools/st7789-frame-check.py --dry-run            # 默认：打印预期帧形状
python3 tools/st7789-frame-check.py --file frame.hex     # 240x240 RGB565
```

Round 13 的 `st7789-spi` 验证用：校验 RGB565 帧缓冲形状
（默认 240×240 = 115200 字节），不触硬件。退出码：`0` OK、
`1` 形状不符、`2` 参数 / 文件错误。

## ov3660-frame-check.py

```sh
python3 tools/ov3660-frame-check.py --dry-run        # 默认：打印预期帧形状
python3 tools/ov3660-frame-check.py --file frame.hex
```

Round 14 的 `ov3660-camera` 验证用：校验 MJPEG 帧标记
（SOI `FF D8`、EOI `FF D9`、最短长度默认 100 字节）。
退出码：`0` OK、`1` 标记/长度不符、`2` 参数 / 文件错误。

## ili9163c-frame-check.py

```sh
python3 tools/ili9163c-frame-check.py --dry-run        # 默认：打印预期帧形状
python3 tools/ili9163c-frame-check.py --file frame.hex
```

Round 14 的 `ili9163c` 验证用：校验 128×128 RGB565 帧缓冲
（32768 字节），不触硬件。退出码：`0` OK、`1` 形状不符、
`2` 参数 / 文件错误。

## lsm6dsox-frame-check.py

```sh
python3 tools/lsm6dsox-frame-check.py --dry-run            # 默认：打印预期帧形状
python3 tools/lsm6dsox-frame-check.py --file frame.hex     # payload + CRC-16（默认 ccitt）
python3 tools/lsm6dsox-frame-check.py --file frame.hex --crc modbus
```

Round 14 的 `lsm6dsox-ble` 验证用：校验 BLE 通知帧的
CRC-16（`--crc ccitt` 默认或 `modbus`）。BLE 发现本身
仍用 `ble-scan.py`。退出码：`0` OK、`1` CRC 不符、`2` 参数 / 文件错误。

## foc-hall-check.py

```sh
python3 tools/foc-hall-check.py --file foc-log.txt --dry-run  # 默认：打印检查意图
python3 tools/foc-hall-check.py --file foc-log.txt
python3 tools/foc-hall-check.py --port /dev/ttyUSB0 --duration 10
```

Round 14 的 `foc-hall` 验证用：解析 `FOC` 日志，判定
20kHz / 1kHz / 200Hz 三环速率是否齐全。退出码：`0` 三环
齐全（PASS）、`1` 不齐（FAIL）、`2` 端口 / 文件错误。

## bme68x-check.py

```sh
python3 tools/bme68x-check.py --file bme-log.txt --dry-run   # 默认：打印检查意图
python3 tools/bme68x-check.py --file bme-log.txt
python3 tools/bme68x-check.py --port /dev/ttyUSB0 --duration 10
```

Round 15 的 `bme68x` 验证用：解析 `BME68x temp … hum … pres …`
完整读数行。退出码：`0` 有完整读数（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。`--dry-run` 不开端口。I2C 地址可用
`i2c-probe.sh --bus <n> --address 0x76 --probe` 探测。

## gray-track-check.py

```sh
python3 tools/gray-track-check.py --file track-log.txt --dry-run  # 默认：打印检查意图
python3 tools/gray-track-check.py --file track-log.txt
python3 tools/gray-track-check.py --port /dev/ttyUSB0 --duration 10
```

Round 15 的 `gray-track-car` 验证用：解析 `TRACK` 状态行，
判定六状态（straight/left/right/sharp-left/sharp-right/lost）
是否出现且无未知状态。退出码：`0` PASS、`1` FAIL、`2` 端口 /
文件错误。

## ds18b20-check.py

```sh
python3 tools/ds18b20-check.py --file ds-log.txt --dry-run   # 默认：打印检查意图
python3 tools/ds18b20-check.py --file ds-log.txt
python3 tools/ds18b20-check.py --port /dev/ttyUSB0 --duration 10
```

Round 15 的 `ds18b20` 验证用：解析 `DS18B20 ... <温度> C`
行，判定 -40..85 °C 的合理读数。宿主无 `/sys/bus/w1` 时
仍可离线解析板端日志。退出码：`0` PASS、`1` FAIL、`2` 端口 /
文件错误。

## hcsr04-check.py

```sh
python3 tools/hcsr04-check.py --file hc-log.txt --dry-run   # 默认：打印检查意图
python3 tools/hcsr04-check.py --file hc-log.txt
python3 tools/hcsr04-check.py --port /dev/ttyUSB0 --duration 10
```

Round 16 的 `hcsr04` 验证用：解析 `HC-SR04 ... <距离> cm`
行，判定 2..400 cm 的合理距离。退出码：`0` 有合理距离
（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## bh1750-check.py

```sh
python3 tools/bh1750-check.py --file bh-log.txt --dry-run   # 默认：打印检查意图
python3 tools/bh1750-check.py --file bh-log.txt
python3 tools/bh1750-check.py --port /dev/ttyUSB0 --duration 10
```

Round 16 的 `bh1750` 验证用：解析 `BH1750 lux <值>` 行，
判定 0..200000 lux 的合理光强。I2C 地址（典型 0x23）
可用 `i2c-probe.sh --bus <n> --address 0x23 --probe` 探测。
退出码：`0` PASS、`1` FAIL、`2` 端口 / 文件错误。

## ina219-check.py

```sh
python3 tools/ina219-check.py --file ina-log.txt --dry-run   # 默认：打印检查意图
python3 tools/ina219-check.py --file ina-log.txt
python3 tools/ina219-check.py --port /dev/ttyUSB0 --duration 10
```

Round 17 的 `ina219` 验证用：解析 `INA219 current … bus …`
完整读数行。退出码：`0` 有完整读数（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。I2C 地址（典型 0x40）可用
`i2c-probe.sh --bus <n> --address 0x40 --probe` 探测。

## yl69-check.py

```sh
python3 tools/yl69-check.py --file yl-log.txt --dry-run     # 默认：打印检查意图
python3 tools/yl69-check.py --file yl-log.txt
python3 tools/yl69-check.py --port /dev/ttyUSB0 --duration 10
```

Round 17 的 `yl69` 验证用：解析 `YL69 moisture <值>%` 行，
判定 0..100 % 的合理读数。ADC 原始采样可用
`adc-sample.py` 收集。退出码：`0` PASS、`1` FAIL、`2` 端口 /
文件错误。

## ph-check.py

```sh
python3 tools/ph-check.py --file ph-log.txt --dry-run    # 默认：打印检查意图
python3 tools/ph-check.py --file ph-log.txt
python3 tools/ph-check.py --port /dev/ttyUSB0 --duration 10
```

Round 18 的 `ph` 验证用：解析 `pH <值>` 行，判定
0..14 的合理读数。ADC 原始采样可用 `adc-sample.py` 收集。
退出码：`0` PASS、`1` FAIL、`2` 端口 / 文件错误。

## sw420-check.py

```sh
python3 tools/sw420-check.py --file sw-log.txt --dry-run   # 默认：打印检查意图
python3 tools/sw420-check.py --file sw-log.txt
python3 tools/sw420-check.py --port /dev/ttyUSB0 --duration 10
```

Round 18 的 `sw420` 验证用：解析 `SW-420 TRIGGERED` 事件行，
判定至少一次触发。退出码：`0` 有触发（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## stepper-check.py

```sh
python3 tools/stepper-check.py --file step-log.txt --dry-run   # 默认：打印检查意图
python3 tools/stepper-check.py --file step-log.txt
python3 tools/stepper-check.py --port /dev/ttyUSB0 --duration 10
```

Round 19 的 `stepper` 验证用：解析 `STEPPER <步数>` 行，
判定至少一次步数报告。退出码：`0` 有报告（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## fan-pwm-check.py

```sh
python3 tools/fan-pwm-check.py --file fan-log.txt --dry-run   # 默认：打印检查意图
python3 tools/fan-pwm-check.py --file fan-log.txt
python3 tools/fan-pwm-check.py --port /dev/ttyUSB0 --duration 10
```

Round 19 的 `fan` 验证用：解析 `FAN` / `PWM` 行的 `duty` 值，
判定至少一个 0..100 的占空比。退出码：`0` 有合理占空比（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## esp8266-check.py

```sh
python3 tools/esp8266-check.py --file esp8266-log.txt --dry-run   # 默认：打印检查意图
python3 tools/esp8266-check.py --file esp8266-log.txt
python3 tools/esp8266-check.py --port /dev/ttyUSB0 --duration 10
```

Round 20 的 `esp8266` 验证用：解析 `ESP8266 ... OK` 响应行，
判定至少一次 AT OK 响应。退出码：`0` 有 OK（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## beep-check.py

```sh
python3 tools/beep-check.py --file beep-log.txt --dry-run   # 默认：打印检查意图
python3 tools/beep-check.py --file beep-log.txt
python3 tools/beep-check.py --port /dev/ttyUSB0 --duration 10
```

Round 20 的 `beep` 验证用：解析 `BEEP ON` / `BEEP TRIGGERED`
事件行，判定至少一次触发。退出码：`0` 有触发（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## ld2410c-check.py

```sh
python3 tools/ld2410c-check.py --file ld-log.txt --dry-run   # 默认：打印检查意图
python3 tools/ld2410c-check.py --file ld-log.txt
python3 tools/ld2410c-check.py --port /dev/ttyUSB0 --duration 10
```

Round 21 的 `ld2410c` 验证用：解析 `LD2410C moving|still dist <值>`
行，判定至少一个 0..500 cm 的距离。退出码：`0` 有合理距离（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## infrared-check.py

```sh
python3 tools/infrared-check.py --file ir-log.txt --dry-run   # 默认：打印检查意图
python3 tools/infrared-check.py --file ir-log.txt
python3 tools/infrared-check.py --port /dev/ttyUSB0 --duration 10
```

Round 21 的 `infrared` 验证用：解析 `IR`/`INFRARED` 行的十六进制
码（`code 0x…`），判定至少一个码。退出码：`0` 有码（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## water-level-check.py

```sh
python3 tools/water-level-check.py --file water-log.txt --dry-run   # 默认：打印检查意图
python3 tools/water-level-check.py --file water-log.txt
python3 tools/water-level-check.py --port /dev/ttyUSB0 --duration 10
```

Round 21 的 `water` 验证用：解析 `WATER <ADC 值>` 行，判定至少
一个 0..4095（12 位 ADC）的读数。退出码：`0` 有合理读数（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## ws2812b-frame-check.py

```sh
python3 tools/ws2812b-frame-check.py --file strip.bin --dry-run   # 默认：打印检查意图
python3 tools/ws2812b-frame-check.py --file strip.bin --leds 4
```

Round 22 的 `ws2812b` 验证用：校验二进制捕获帧字节数是 3 的倍数
（每 LED 一个 GRB 三元组）；`--leds` 指定期望 LED 数。退出码：
`0` 形状正确（PASS）、`1` 形状错误（FAIL）、`2` 文件错误。

## light-sensor-check.py

```sh
python3 tools/light-sensor-check.py --file light-log.txt --dry-run   # 默认：打印检查意图
python3 tools/light-sensor-check.py --file light-log.txt
python3 tools/light-sensor-check.py --port /dev/ttyUSB0 --duration 10
```

Round 22 的 `light-sensor` 验证用：解析 `LIGHT <ADC 值>` 行，判定
至少一个 0..4095（12 位 ADC）的读数。退出码：`0` 有合理读数（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## timer-check.py

```sh
python3 tools/timer-check.py --file timer-log.txt --dry-run   # 默认：打印检查意图
python3 tools/timer-check.py --file timer-log.txt
python3 tools/timer-check.py --port /dev/ttyUSB0 --duration 10
```

Round 22 的 `timer` 验证用：解析 `TIMER <数值>` 周期/计数报告，
判定至少一次报告。退出码：`0` 有报告（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## oled-frame-check.py

```sh
python3 tools/oled-frame-check.py --file oled.bin --dry-run   # 默认：打印检查意图
python3 tools/oled-frame-check.py --file oled.bin              # 默认 128x64 = 1024 字节
python3 tools/oled-frame-check.py --file oled.bin --width 200 --height 200
```

Round 23 的 `oled` 验证用：校验二进制捕获帧缓冲区字节数等于
`width * (height / 8)`（1 位像素）。退出码：`0` 形状正确（PASS）、
`1` 形状错误（FAIL）、`2` 文件错误。

## automation-check.py

```sh
python3 tools/automation-check.py --file auto-log.txt --dry-run   # 默认：打印检查意图
python3 tools/automation-check.py --file auto-log.txt
python3 tools/automation-check.py --port /dev/ttyUSB0 --duration 10
```

Round 23 的 `automation` 验证用：解析 `GPIO <引脚> HIGH|LOW`
状态行，判定至少一次状态记录（同时出现 HIGH 与 LOW 时提示已
观测到切换）。退出码：`0` 有状态（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## m24c64-check.py

```sh
python3 tools/m24c64-check.py --file m24-log.txt --dry-run   # 默认：打印检查意图
python3 tools/m24c64-check.py --file m24-log.txt
python3 tools/m24c64-check.py --port /dev/ttyUSB0 --duration 10
```

Round 24 的 `m24c64` 验证用：解析 `M24C64 write|read offset <值>`
行，判定至少一个 0..8191（64 KiB）的偏移。退出码：`0` 有合理
偏移（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## mqtt-check.py

```sh
python3 tools/mqtt-check.py --file mqtt-log.txt --dry-run   # 默认：打印检查意图
python3 tools/mqtt-check.py --file mqtt-log.txt
python3 tools/mqtt-check.py --port /dev/ttyUSB0 --duration 10
```

Round 24 的 `mqtt` 验证用：解析 `MQTT PUBLISH` 行，判定至少一次
发布。退出码：`0` 有发布（PASS）、`1` 无（FAIL）、`2` 端口 /
文件错误。

## l293d-check.py

```sh
python3 tools/l293d-check.py --file l293d-log.txt --dry-run   # 默认：打印检查意图
python3 tools/l293d-check.py --file l293d-log.txt
python3 tools/l293d-check.py --port /dev/ttyUSB0 --duration 10
```

Round 25 的 `l293d-motor` 验证用：解析 `L293D FORWARD|REVERSE
speed|duty <值>` 行，判定至少一个 0..100 的速度。退出码：`0`
有合理速度（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## seven-segment-check.py

```sh
python3 tools/seven-segment-check.py --file seg-log.txt --dry-run   # 默认：打印检查意图
python3 tools/seven-segment-check.py --file seg-log.txt
python3 tools/seven-segment-check.py --port /dev/ttyUSB0 --duration 10
```

Round 25 的 `seven-segment` 验证用：解析 `7SEG`/`SEVEN` 行的
`digit <值>`，判定至少一个 0..9 的数字。退出码：`0` 有数字
（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## lcd-check.py

```sh
python3 tools/lcd-check.py --file lcd-log.txt --dry-run   # 默认：打印检查意图
python3 tools/lcd-check.py --file lcd-log.txt
python3 tools/lcd-check.py --port /dev/ttyUSB0 --duration 10
```

Round 25 的 `lcd16x2` 验证用：解析 `LCD line|char|text <可打印>`
行，判定至少一行可打印字符。退出码：`0` 有（PASS）、`1` 无
（FAIL）、`2` 端口 / 文件错误。

## json-check.py

```sh
python3 tools/json-check.py --file json-log.txt --dry-run   # 默认：打印检查意图
python3 tools/json-check.py --file json-log.txt
python3 tools/json-check.py --port /dev/ttyUSB0 --duration 10
```

Round 26 的 `json` 验证用：逐行校验以 `{` 或 `[` 开头的文本，
判定至少一个合法 JSON 对象/数组。退出码：`0` 有合法 JSON（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## onenet-check.py

```sh
python3 tools/onenet-check.py --file onenet-log.txt --dry-run   # 默认：打印检查意图
python3 tools/onenet-check.py --file onenet-log.txt
python3 tools/onenet-check.py --port /dev/ttyUSB0 --duration 10
```

Round 26 的 `one-net` 验证用：解析 `ONENET PUBLISH|OK|SUCCESS`
行，判定至少一次发布或成功响应。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## modbus-frame-check.py

```sh
python3 tools/modbus-frame-check.py --file frame.bin --dry-run   # 默认：打印检查意图
python3 tools/modbus-frame-check.py --file frame.bin
```

Round 27 的 `w5500-modbus` 验证用：校验二进制捕获的 Modbus RTU
帧至少 4 字节且末两字节为 CRC-16 Modbus 校验和。退出码：`0`
CRC 正确（PASS）、`1` 不符（FAIL）、`2` 文件错误。

## usart-echo-check.py

```sh
python3 tools/usart-echo-check.py --file usart-log.txt --dry-run   # 默认：打印检查意图
python3 tools/usart-echo-check.py --file usart-log.txt
python3 tools/usart-echo-check.py --port /dev/ttyUSB0 --duration 10
```

Round 27 的 `usart` 验证用：解析 `USART ECHO|RX` 行，判定至少
一次回显/接收。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2`
端口 / 文件错误。

## bno055-check.py

```sh
python3 tools/bno055-check.py --file bno-log.txt --dry-run   # 默认：打印检查意图
python3 tools/bno055-check.py --file bno-log.txt
python3 tools/bno055-check.py --port /dev/ttyUSB0 --duration 10
```

Round 28 的 `bno055` 验证用：解析 `BNO055 heading|pitch|roll`
三角度，判定每个角度在 -180..180 内。退出码：`0` 有合理
姿态（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## adc-check.py

```sh
python3 tools/adc-check.py --file adc-log.txt --dry-run   # 默认：打印检查意图
python3 tools/adc-check.py --file adc-log.txt
python3 tools/adc-check.py --port /dev/ttyUSB0 --duration 10
```

Round 28 的 `adc` 验证用：解析 `ADC raw <值>` 单通道原始
采样，判定至少一个 0..4095 的读数。退出码：`0` 有合理
读数（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## spi-check.py

```sh
python3 tools/spi-check.py --file spi-log.txt --dry-run   # 默认：打印检查意图
python3 tools/spi-check.py --file spi-log.txt
python3 tools/spi-check.py --port /dev/ttyUSB0 --duration 10
```

Round 29 的 `spi` 验证用：解析 `SPI TX <字节数>` 行，判定至少
一次发送报告。退出码：`0` 有报告（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## i2c-check.py

```sh
python3 tools/i2c-check.py --file i2c-log.txt --dry-run   # 默认：打印检查意图
python3 tools/i2c-check.py --file i2c-log.txt
python3 tools/i2c-check.py --port /dev/ttyUSB0 --duration 10
```

Round 29 的 `i2c` 验证用：解析 `I2C TX|RX addr 0x…` 行，判定
至少一个 0x00..0x7F 的地址。退出码：`0` 有合理地址（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## am2320-check.py

```sh
python3 tools/am2320-check.py --file am-log.txt --dry-run   # 默认：打印检查意图
python3 tools/am2320-check.py --file am-log.txt
python3 tools/am2320-check.py --port /dev/ttyUSB0 --duration 10
```

Round 30 的 `am2320` 验证用：解析 `AM2320 temp|hum` 温度/
湿度对，判定温度在 -40..85 °C、湿度在 0..100%。退出码：`0`
有合理读数（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## ws0010-check.py

```sh
python3 tools/ws0010-check.py --file ws0010-log.txt --dry-run   # 默认：打印检查意图
python3 tools/ws0010-check.py --file ws0010-log.txt
python3 tools/ws0010-check.py --port /dev/ttyUSB0 --duration 10
```

Round 31 的 `ws0010` 验证用：解析 `WS0010`/`OLED` 行的可打印
`char|text|line` 内容，判定至少一行。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## gpio-interrupt-check.py

```sh
python3 tools/gpio-interrupt-check.py --file irq-log.txt --dry-run   # 默认：打印检查意图
python3 tools/gpio-interrupt-check.py --file irq-log.txt
python3 tools/gpio-interrupt-check.py --port /dev/ttyUSB0 --duration 10
```

Round 32 的 `gpio-interrupt` 验证用：解析 `GPIO … INTERRUPT|IRQ`
事件行，判定至少一次中断。退出码：`0` 有中断（PASS）、`1` 无
（FAIL）、`2` 端口 / 文件错误。

## blink-check.py

```sh
python3 tools/blink-check.py --file blink-log.txt --dry-run   # 默认：打印检查意图
python3 tools/blink-check.py --file blink-log.txt
python3 tools/blink-check.py --port /dev/ttyUSB0 --duration 10
```

Round 32 的 `blink` 验证用：解析 `BLINK`/`LED` 的 `ON|OFF`
状态行，判定至少一次状态（同时出现 ON 与 OFF 时报告完整
切换）。退出码：`0` 有状态（PASS）、`1` 无（FAIL）、`2`
端口 / 文件错误。

## ch348-check.py

```sh
python3 tools/ch348-check.py --file ch348-log.txt --dry-run   # 默认：打印检查意图
python3 tools/ch348-check.py --file ch348-log.txt
python3 tools/ch348-check.py --port /dev/ttyUSB0 --duration 10
```

Round 33 的 `ch348` 验证用：解析 `CH348 ECHO|RX channel <0..7>`
行，判定至少一次 8 路回显。退出码：`0` 有回显（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## uart-echo-it-check.py

```sh
python3 tools/uart-echo-it-check.py --file echoit-log.txt --dry-run   # 默认：打印检查意图
python3 tools/uart-echo-it-check.py --file echoit-log.txt
python3 tools/uart-echo-it-check.py --port /dev/ttyUSB0 --duration 10
```

Round 34 的 `uart-echo-it` 验证用：解析 `UART`/`USART` 的
`ECHO` 且由 `INTERRUPT|IT|IRQ` 处理的行，判定至少一次中断
回显。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 /
文件错误。

## spi-dma-check.py

```sh
python3 tools/spi-dma-check.py --file dma-log.txt --dry-run   # 默认：打印检查意图
python3 tools/spi-dma-check.py --file dma-log.txt
python3 tools/spi-dma-check.py --port /dev/ttyUSB0 --duration 10
```

Round 34 的 `spi-dma` 验证用：解析 `SPI DMA TX|RX <字节数>`
行，判定至少一次 DMA 传输。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## pn532-check.py

```sh
python3 tools/pn532-check.py --file pn-log.txt --dry-run   # 默认：打印检查意图
python3 tools/pn532-check.py --file pn-log.txt
python3 tools/pn532-check.py --port /dev/ttyUSB0 --duration 10
```

Round 35 的 `pn532-spi` 验证用：解析 `PN532 UID <十六进制>`
行，判定 UID 长度在 4..10 字节。退出码：`0` 有合法 UID
（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## usart-dma-check.py

```sh
python3 tools/usart-dma-check.py --file udma-log.txt --dry-run   # 默认：打印检查意图
python3 tools/usart-dma-check.py --file udma-log.txt
python3 tools/usart-dma-check.py --port /dev/ttyUSB0 --duration 10
```

Round 35 的 `usart-dma` 验证用：解析 `USART DMA TX|RX
<字节数>` 行，判定至少一次 DMA 传输。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## usb-numpad-check.py

```sh
python3 tools/usb-numpad-check.py --file numpad-log.txt --dry-run   # 默认：打印检查意图
python3 tools/usb-numpad-check.py --file numpad-log.txt
python3 tools/usb-numpad-check.py --port /dev/ttyUSB0 --duration 10
```

Round 36 的 `usb-numpad` 验证用：解析 `NUMPAD`/`HID` 行的
`key <码>`，判定至少一次键报告。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## ds18b20-multi-check.py

```sh
python3 tools/ds18b20-multi-check.py --file ds-multi-log.txt --dry-run   # 默认：打印检查意图
python3 tools/ds18b20-multi-check.py --file ds-multi-log.txt
python3 tools/ds18b20-multi-check.py --port /dev/ttyUSB0 --duration 10
```

Round 37 的 `ds18b20-it` 验证用：解析 `DS18B20 ROM <28…>`
行，判定至少 2 个不同传感器且温度在 -40..85 °C。退出码：
`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## hcsr04-dma-check.py

```sh
python3 tools/hcsr04-dma-check.py --file hdma-log.txt --dry-run   # 默认：打印检查意图
python3 tools/hcsr04-dma-check.py --file hdma-log.txt
python3 tools/hcsr04-dma-check.py --port /dev/ttyUSB0 --duration 10
```

Round 38 的 `hcsr04-dma` 验证用：解析 `HC-SR04 DMA|AVG
<距离> cm` 行，判定至少一个 2..400 cm 的平均距离。退出码：
`0` 有合理平均（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## gamepad-servo-check.py

```sh
python3 tools/gamepad-servo-check.py --file gp-log.txt --dry-run   # 默认：打印检查意图
python3 tools/gamepad-servo-check.py --file gp-log.txt
python3 tools/gamepad-servo-check.py --port /dev/ttyUSB0 --duration 10
```

Round 39 的 `usb-gamepad-servos` 验证用：解析 `GAMEPAD` 行的
`axis <名> <值>`（-32768..32767）/ `button <号> <状态>` 与
`SERVO ch <通道> angle <角度>`（0..180 度），判定至少一次手柄
报告且至少一个合理舵机角度。退出码：`0` 有（PASS）、`1` 无
（FAIL）、`2` 端口 / 文件错误。

## flash-eeprom-check.py

```sh
python3 tools/flash-eeprom-check.py --file fe-log.txt --dry-run   # 默认：打印检查意图
python3 tools/flash-eeprom-check.py --file fe-log.txt
python3 tools/flash-eeprom-check.py --port /dev/ttyUSB0 --duration 10
```

Round 39 的 `flash-eeprom` 验证用：解析 `FLASH EEPROM` /
`EEPROM` 行的 `WRITE|READ|ERASE addr <地址> value <值>`，判定
至少一次写且至少一次同地址同值读回。退出码：`0` 有匹配读回
（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## iperf3-check.py

```sh
python3 tools/iperf3-check.py --file iperf-log.txt --dry-run   # 默认：打印检查意图
python3 tools/iperf3-check.py --file iperf-log.txt
python3 tools/iperf3-check.py --port /dev/ttyUSB0 --duration 10
```

Round 40 的 `iperf3-client` 验证用：解析 `IPERF3` 行的
`direction forward|reverse`、`streams <数>`（1..8）与
`bandwidth <值> Kbits|Mbits|Gbits/sec`，判定至少一个带宽
大于 0 的结果且并行流数在 1..8 内。退出码：`0` 有（PASS）、
`1` 无或超限（FAIL）、`2` 端口 / 文件错误。

## ctap-frame-check.py

```sh
python3 tools/ctap-frame-check.py --file ctap-log.txt --dry-run   # 默认：打印检查意图
python3 tools/ctap-frame-check.py --file ctap-log.txt
python3 tools/ctap-frame-check.py --port /dev/ttyUSB0 --duration 10
```

Round 41 的 `fido2-key` 验证用：解析 `CTAP` 行的帧类型
（`init`/`ping`/`keepalive`/`cancel`/`error`/`response`）、
`channel <通道>` 与 `length <长度>`（0..1024 字节），判定
至少一个合理帧。退出码：`0` 有（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## sds011-check.py

```sh
python3 tools/sds011-check.py --file sds-log.txt --dry-run   # 默认：打印检查意图
python3 tools/sds011-check.py --file sds-log.txt
python3 tools/sds011-check.py --port /dev/ttyUSB0 --duration 10
```

Round 41 的 `sds011` 验证用：解析 `SDS011` 行的
`PM2.5 <值>` 与 `PM10 <值>`（ug/m3，0..1000），判定至少
一次两者齐全且合理的读数。退出码：`0` 有（PASS）、`1` 无
（FAIL）、`2` 端口 / 文件错误。

## bt-bridge-check.py

```sh
python3 tools/bt-bridge-check.py --file bt-log.txt --dry-run   # 默认：打印检查意图
python3 tools/bt-bridge-check.py --file bt-log.txt
python3 tools/bt-bridge-check.py --port /dev/ttyUSB0 --duration 10
```

Round 42 的 `bt-bridge` 验证用：解析 `BRIDGE` / `BT-BRIDGE`
行的 `key <码>`（0..255）与 `mouse dx <值> dy <值>`
（-127..127），判定至少一次键报告且至少一次鼠标移动。
退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## usb-print-check.py

```sh
python3 tools/usb-print-check.py --file print-log.txt --dry-run   # 默认：打印检查意图
python3 tools/usb-print-check.py --file print-log.txt
python3 tools/usb-print-check.py --port /dev/ttyUSB0 --duration 10
```

Round 43 的 `usb-print-server` 验证用：解析 `USB-PRINT` 行的
USB Printer class 设备检测与 `port 9100` 会话转发字节数，
判定至少一个打印设备且至少一次转发字节数大于 0。退出码：
`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## artnet-dmx-check.py

```sh
python3 tools/artnet-dmx-check.py --file art-log.txt --dry-run   # 默认：打印检查意图
python3 tools/artnet-dmx-check.py --file art-log.txt
python3 tools/artnet-dmx-check.py --port /dev/ttyUSB0 --duration 10
```

Round 44 的 `artnet-dmx` 验证用：解析 `ARTNET` 行的
`universe <号>`（0..15）与通道数（1..512）及 `DMX` 行的帧
通道数（1..512），判定至少一个合理宇宙报告且至少一个合理
DMX 帧。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 /
文件错误。

## obd-kline-check.py

```sh
python3 tools/obd-kline-check.py --file obd-log.txt --dry-run   # 默认：打印检查意图
python3 tools/obd-kline-check.py --file obd-log.txt
python3 tools/obd-kline-check.py --port /dev/ttyUSB0 --duration 10
```

Round 45 的 `obd-kline` 验证用：解析 `OBD` 行的
`PID <号> value <值>`（0..255）与 DTC 码（`P`/`C`/`B`/`U`
+ 4 位十六进制），判定至少一个合理 PID 且至少一个 DTC 或
显式无 DTC 报告。退出码：`0` 有（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## uprint-check.py

```sh
python3 tools/uprint-check.py --file up-log.txt --dry-run   # 默认：打印检查意图
python3 tools/uprint-check.py --file up-log.txt
python3 tools/uprint-check.py --port /dev/ttyUSB0 --duration 10
```

Round 46 的 `uprint` 验证用：解析 `UPRINT` 行的 G-code
（`G0`..`G999`）与 `M73 P <值>` 进度（0..100 %），判定至少
一行 G-code 且至少一个合理 M73 进度。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## bms-can-check.py

```sh
python3 tools/bms-can-check.py --file bms-log.txt --dry-run   # 默认：打印检查意图
python3 tools/bms-can-check.py --file bms-log.txt
python3 tools/bms-can-check.py --port /dev/ttyUSB0 --duration 10
```

Round 47 的 `usb-bms-can` 验证用：解析 `BMS` 行的
`voltage <值>`（0..100 V）、`current <值>`（-500..500 A）、
`delta <值>`（0..1000 mV）与 `CAN id 0x300` 帧，判定至少
一行合理 BMS 数据且至少一个 0x300 帧。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## mi-remote-check.py

```sh
python3 tools/mi-remote-check.py --file mi-log.txt --dry-run   # 默认：打印检查意图
python3 tools/mi-remote-check.py --file mi-log.txt
python3 tools/mi-remote-check.py --port /dev/ttyUSB0 --duration 10
```

Round 48 的 `mi-remote` 验证用：解析 `REMOTE` 行的
`key <码>`（0..255 或命名键）与 `cursor|move dx <值> dy <值>`
（-127..127），判定至少一次键事件且至少一次光标移动。退出
码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## bittorrent-tracker-check.py

```sh
python3 tools/bittorrent-tracker-check.py --file bt-log.txt --dry-run   # 默认：打印检查意图
python3 tools/bittorrent-tracker-check.py --file bt-log.txt
python3 tools/bittorrent-tracker-check.py --port /dev/ttyUSB0 --duration 10
```

Round 49 的 `bittorrent-tracker` 验证用：解析 `TRACKER` 行的
`announce info_hash <40 位十六进制>`、端口（6969 / 80）与
`peers <数>`，判定至少一个 announce 且至少一个 peer 报告。
退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## uart-ota-check.py

```sh
python3 tools/uart-ota-check.py --file uo-log.txt --dry-run   # 默认：打印检查意图
python3 tools/uart-ota-check.py --file uo-log.txt
python3 tools/uart-ota-check.py --port /dev/ttyUSB0 --duration 10
```

Round 49 的 `uart-ota` 验证用：解析 `UART-OTA` 行的
`capture bytes <数>` 与 `replay|backlog bytes <数>`，判定至少
一次捕获且至少一次回放字节数大于 0。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## wifi-observatory-check.py

```sh
python3 tools/wifi-observatory-check.py --file wo-log.txt --dry-run   # 默认：打印检查意图
python3 tools/wifi-observatory-check.py --file wo-log.txt
python3 tools/wifi-observatory-check.py --port /dev/ttyUSB0 --duration 10
```

Round 50 的 `wifi-observatory` 验证用：解析 `OBSERVATORY` 行的
`/api/v1/` 路径、`version <数>`（1..9）与 AP 数，判定至少一
个 `/api/v1/` 报告且至少一个合理版本 / AP 数报告。退出码：
`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## ppp-dial-check.py

```sh
python3 tools/ppp-dial-check.py --file ppp-log.txt --dry-run   # 默认：打印检查意图
python3 tools/ppp-dial-check.py --file ppp-log.txt
python3 tools/ppp-dial-check.py --port /dev/ttyUSB0 --duration 10
```

Round 50 的 `sim7670g-ppp` 验证用：解析 `PPP` 行的状态
（`init`/`dialing`/`connected`/`disconnected`/`error`）与
`connected` 时的 IPv4 地址，判定至少一次带合法 IPv4 的连
接报告。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 /
文件错误。

## audio-spectrum-check.py

```sh
python3 tools/audio-spectrum-check.py --file as-log.txt --dry-run   # 默认：打印检查意图
python3 tools/audio-spectrum-check.py --file as-log.txt
python3 tools/audio-spectrum-check.py --port /dev/ttyUSB0 --duration 10
```

Round 51 的 `audio-spectrum` 验证用：解析 `SPECTRUM` 行的
`bin`（0..511）、频率（0..8000 Hz）与 `db`（-120..0），判定
至少一个合理三元组。退出码：`0` 有（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## usb-kbd-check.py

```sh
python3 tools/usb-kbd-check.py --file kbd-log.txt --dry-run   # 默认：打印检查意图
python3 tools/usb-kbd-check.py --file kbd-log.txt
python3 tools/usb-kbd-check.py --port /dev/ttyUSB0 --duration 10
```

Round 51 的 `usb-kbd-monitor` 验证用：解析 `KBD` 行的 8 字
节 boot 报告（修饰键字节 + 键用法）或 `mod=`/`keys=` 形式，
判定至少一个带合法修饰键与至少一个键的报告。退出码：`0`
有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## max31856-check.py

```sh
python3 tools/max31856-check.py --file max-log.txt --dry-run   # 默认：打印检查意图
python3 tools/max31856-check.py --file max-log.txt
python3 tools/max31856-check.py --port /dev/ttyUSB0 --duration 10
```

Round 52 的 `max31856` 验证用：解析 `MAX31856` 行的热端
温度（-200..1300 °C）、可选冷端温度（-55..125 °C）与故障
标志，判定至少一个无故障的合理读数。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## tmag3001-check.py

```sh
python3 tools/tmag3001-check.py --file tmag-log.txt --dry-run   # 默认：打印检查意图
python3 tools/tmag3001-check.py --file tmag-log.txt
python3 tools/tmag3001-check.py --port /dev/ttyUSB0 --duration 10
```

Round 53 的 `tmag3001` 验证用：解析 `TMAG3001` 行的 X / Y /
Z 磁场分量（-2..2 gauss），判定至少一个合理三元组。退出
码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## ax25-check.py

```sh
python3 tools/ax25-check.py --file ax25-log.txt --dry-run   # 默认：打印检查意图
python3 tools/ax25-check.py --file ax25-log.txt
python3 tools/ax25-check.py --port /dev/ttyUSB0 --duration 10
```

Round 54 的 `ax25-decode` 验证用：解析 `AX25` 行的源 / 目的
呼号（1..6 位大写字母数字、可选 `-SSID` 0..15）与非空信息
域，支持 `src=`/`dst=`/`info=` 形式与位置形式（`K1ABC >
APRS-0 : ...`）；判定至少一条合理报告。退出码：`0` 有
（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## motor-monitor-check.py

```sh
python3 tools/motor-monitor-check.py --file motor-log.txt --dry-run   # 默认：打印检查意图
python3 tools/motor-monitor-check.py --file motor-log.txt
python3 tools/motor-monitor-check.py --port /dev/ttyUSB0 --duration 10
```

Round 55 的 `motor-monitor` 验证用：解析 `MOTOR-MONITOR` /
`MOTOR` / `FFT` 行的 RPM（0..6000，TCRT5000 按叶片测速）、
每转一次振动分量（0..100，ADXL345 + FFT）、健康基线
（0..100）与健康判定（ok / healthy / imbalance 等），支持
`rpm=`/`1x=`/`baseline=`/`health=` 形式与位置形式；判定至少
一条合理报告。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2`
端口 / 文件错误。

## cinema-3d-check.py

```sh
python3 tools/cinema-3d-check.py --file cinema-log.txt --dry-run   # 默认：打印检查意图
python3 tools/cinema-3d-check.py --file cinema-log.txt
python3 tools/cinema-3d-check.py --port /dev/ttyUSB0 --duration 10
```

Round 56 的 `cinema-3d` 验证用：解析 `CINEMA-3D` /
`ILI9341` / `RENDER` 行的帧率（fps 0..120）、输出分辨率
（1..4096×1..4096）与帧时间（frame_ms 0..1000，可选），
支持 `fps=`/`resolution=`/`frame_ms=` 形式与位置形式；判定
至少一条合理报告。退出码：`0` 有（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## elv1-check.py

```sh
python3 tools/elv1-check.py --file elv1-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-check.py --file elv1-log.txt
python3 tools/elv1-check.py --port /dev/ttyUSB0 --duration 10
```

Round 57 的 `elv1-decode` 验证用：解析 `ELV1` / `TELEGRAM`
行的 OBIS 代码（4..6 组点分数字、可选 `(kWh)` 等单位后缀）、
非空值与校验和标记（ok / pass / valid）；坏校验和、截断帧、
畸形 OBIS 不计入。支持 `obis=`/`value=`/`checksum=` 形式与
位置形式。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 /
文件错误。

## f429-mnist-check.py

```sh
python3 tools/f429-mnist-check.py --file mnist-log.txt --dry-run   # 默认：打印检查意图
python3 tools/f429-mnist-check.py --file mnist-log.txt
python3 tools/f429-mnist-check.py --port /dev/ttyUSB0 --duration 10
```

Round 57 的 `f429-mnist` 验证用：解析 `MNIST` /
`F429-MNIST` / `INFERENCE` 行的数字（整数 0..9）、置信度
（0..1）与推理延迟（latency_ms 0..10000，可选），支持
`digit=`/`confidence=`/`latency_ms=` 形式与位置形式；判定
至少一条合理报告。退出码：`0` 有（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## wifi-nat-dns-check.py

```sh
python3 tools/wifi-nat-dns-check.py --file wnd-log.txt --dry-run   # 默认：打印检查意图
python3 tools/wifi-nat-dns-check.py --file wnd-log.txt
python3 tools/wifi-nat-dns-check.py --port /dev/ttyUSB0 --duration 10
```

Round 58 的 `wifi-nat-dns` 验证用：解析 `WIFI-NAT-DNS` /
`NAT-DNS` / `DNS-RELAY` / `AP-NAT` 行的 AP 子网（合法
CIDR，八位组 0..255、前缀 0..32）、NAT 状态（on / forward
/ enabled）与 DNS 上游 IPv4 及端口（1..65535，缺省 53），
支持 `subnet=`/`nat=`/`dns_upstream=`/`dns_port=` 形式与
位置形式。无效子网、NAT 关闭、缺 DNS 上游、坏端口不计入。
退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错
误。

## ghostlight-check.py

```sh
python3 tools/ghostlight-check.py --file ghostlight-log.txt --dry-run   # 默认：打印检查意图
python3 tools/ghostlight-check.py --file ghostlight-log.txt
python3 tools/ghostlight-check.py --port /dev/ttyUSB0 --duration 10
```

Round 59 的 `ghostlight-node` 验证用：解析 `GHOSTLIGHT` /
`NODE` / `RS485` 行的节点 id（1..255）、心跳标记
（present / ok / alive）、RS485 帧报告（通道 0..1、字节
数 1..256）与 W5500 链路状态（up / ok），支持
`node=`/`heartbeat=`/`rs485=`/`link=` 形式与位置形式；缺
心跳、坏 RS485 帧、链路 down 不计入。退出码：`0` 有
（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## f429-chars-check.py

```sh
python3 tools/f429-chars-check.py --file chars-log.txt --dry-run   # 默认：打印检查意图
python3 tools/f429-chars-check.py --file chars-log.txt
python3 tools/f429-chars-check.py --port /dev/ttyUSB0 --duration 10
```

Round 59 的 `f429-chars` 验证用：解析 `CHARS` /
`F429-CHARS` / `GRU` 行的预测字母（单大写 A..Z）、置信
度（0..1）与推理延迟（latency_ms 0..10000，可选），支持
`letter=`/`confidence=`/`latency_ms=` 形式与位置形式；判定
至少一条合理报告。退出码：`0` 有（PASS）、`1` 无（FAIL）、
`2` 端口 / 文件错误。

## uac2-host-check.py

```sh
python3 tools/uac2-host-check.py --file uac2-log.txt --dry-run   # 默认：打印检查意图
python3 tools/uac2-host-check.py --file uac2-log.txt
python3 tools/uac2-host-check.py --port /dev/ttyUSB0 --duration 10
```

Round 60 的 `uac2-host` 验证用：解析 `UAC2-HOST` /
`UAC2` / `USB-AUDIO` 行的 USB 设备路径（如 `1-1.2`）、
UAC2 描述符状态（ok / parsed / valid）与流状态
（idle / running / stopped），支持 `device=`/`descriptor=`/
`stream=` 形式与位置形式；缺设备、坏描述符、无效流状态
不计入。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口
/ 文件错误。

## netlink-check.py

```sh
python3 tools/netlink-check.py --file netlink-log.txt --dry-run   # 默认：打印检查意图
python3 tools/netlink-check.py --file netlink-log.txt
python3 tools/netlink-check.py --port /dev/ttyUSB0 --duration 10
```

Round 61 的 `netlink-core` 验证用：解析 `NETLINK` /
`SATURN-MODEM` 行的帧有效性（ok / valid）、拨号 / 应答
状态（idle / dialing / answering / connected /
disconnected）与 PPP 协商阶段（idle / negotiating /
established / failed），支持 `frame=`/`state=`/`ppp=` 形
式与位置形式；PASS 要求至少一条合理报告且至少一条到达
connected + established。坏帧、错误状态、截断协商不计入。
退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件
错误。

## wifi-csi-flip-check.py

```sh
python3 tools/wifi-csi-flip-check.py --file csi-log.txt --dry-run   # 默认：打印检查意图
python3 tools/wifi-csi-flip-check.py --file csi-log.txt
python3 tools/wifi-csi-flip-check.py --port /dev/ttyUSB0 --duration 10
```

Round 62 的 `wifi-csi-flip` 验证用：解析 `WIFI-CSI-FLIP`
/ `CSI-FLIP` / `WIFI-CSI` 行的样本数（整数 1..100000）、
翻转率（0..1）与采集窗口（0..3600 秒），支持
`samples=`/`flip_rate=`/`window=` 形式与位置形式；样本
数为 0、翻转率越界、缺窗口不计入。退出码：`0` 有
（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误。

## csi-pose-rx-check.py

```sh
python3 tools/csi-pose-rx-check.py --file csi-log.txt --dry-run   # 默认：打印检查意图
python3 tools/csi-pose-rx-check.py --file csi-log.txt
python3 tools/csi-pose-rx-check.py --port /dev/ttyUSB0 --baud 921600 --duration 10
```

Round 63 的 `csi-pose-rx` 验证用：解析 `CSI-POSE-RX` /
`CSI-POSE` / `POSE-RX` 行的帧大小（须为 130 字节）、
子载波数（整数 1..256）、采样率（0..10000）与串口波特率
（9600、19200、38400、57600、115200、230400、460800、
921600），支持 `frame_size=`/`subcarriers=`/`sample_rate=`/
`baud=` 形式与位置形式 `CSI-POSE-RX 130 64 100 921600`；
帧大小不为 130、子载波数为 0、波特率不在标准列表内不
计入。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 /
文件错误。

## weather-station-check.py

```sh
python3 tools/weather-station-check.py --file ws-log.txt --dry-run   # 默认：打印检查意图
python3 tools/weather-station-check.py --file ws-log.txt
python3 tools/weather-station-check.py --port /dev/ttyUSB0 --duration 10
```

Round 64 的 `weather-station` 验证用：解析 `WEATHER-STATION` /
`WEATHER` / `BME280` / `ST7735` / `DISPLAY` 行，要求同一行
同时给出温度（-40..85 °C）、湿度（0..100 %）与气压
（300..1100 hPa），支持 `temp=`/`hum=`/`pres=` 形式（`Pa`
自动换算为 hPa）与位置形式；同时要求至少一条显示状态
（`on`/`ok`/`ready`/`updated`/`showing`/`init`/`displayed`）。
缺压力、越界读数或缺显示状态不计入。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误。

## mtcnn-core-check.py

```sh
python3 tools/mtcnn-core-check.py --file mtcnn-log.txt --dry-run   # 默认：打印检查意图
python3 tools/mtcnn-core-check.py --file mtcnn-log.txt
python3 tools/mtcnn-core-check.py --port /dev/ttyUSB0 --duration 10
```

Round 65 的 `mtcnn-core` 验证用：解析 `MTCNN-CORE` /
`MTCNN` 行的级联阶段（p-net / r-net / o-net，也接受
pnet / rnet / onnet）、帧宽与帧高（均须为正整数）、候选
数（整数且 >= 0）与候选框坐标（x,y,w,h 须在帧内且框
数与候选数一致），支持 `stage=`/`width=`/`height=`/
`count=` 与 `box=`/`boxes=` 形式（`boxes=` 可用分号
分隔多个框）与位置形式
`MTCNN-CORE P-Net 320 240 2 10,20,50,40 100,80,60,60`；
负候选数、框越界、未知阶段或框数与候选数不一致不
计入。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 /
文件错误。

## elv1-sml-check.py

```sh
python3 tools/elv1-sml-check.py --file sml-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-sml-check.py --file sml-log.txt
python3 tools/elv1-sml-check.py --port /dev/ttyUSB0 --duration 10
```

Round 66 的 `elv1-sml` 验证用：解析 `SML` / `ELV1-SML`
行，要求帧起始序列（四个 `1B`）、帧结束序列、CRC16
结果 ok 与合法 OBIS（SML 六组 `a-b:c.d.e*f`，每组
0..255，或 4..6 组点分形式），支持 `start=`/`end=`/
`crc=`（或 `crc16=`）/`obis=` 形式与裸状态词形式
（`start ok end ok crc ok`）；也接受十六进制帧转储
（空格分隔或连续），此时重算 CRC-16/CCITT
（多项式 `0x1021`、初值 `0x0000`，覆盖起始序列至
`0x0A`）并核对长度字段、传输除数 `01 01`、起始字节
`0x76` 与结束字节 `0x0A`。坏 CRC、截断帧（缺结束
序列或长度不符）或畸形 OBIS 不计入。退出码：`0` 有
（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误（含非
UTF-8 文件与无效波特率）。

## saturn-netlink-check.py

```sh
python3 tools/saturn-netlink-check.py --file saturn-log.txt --dry-run   # 默认：打印检查意图
python3 tools/saturn-netlink-check.py --file saturn-log.txt
python3 tools/saturn-netlink-check.py --port /dev/ttyUSB0 --duration 10
```

Round 67 的 `saturn-netlink` 验证用：解析 `SATURN-NETLINK`
行，要求拨号字符串（`ATDT` / `ATDP` 加号码，或裸号码，
至少 3 位数字）、拨号 / 应答状态（idle / dialing /
answering / connected / disconnected / error）与 PPP 协商
阶段（idle / negotiating / lcp / authentication / ipcp /
established / failed），支持 `dial=`（或 `dial_string=`）/
`state=`/`ppp=`（或 `stage=` / `negotiation=`）形式与位置
形式 `SATURN-NETLINK ATDT0912345678 dialing negotiating`；
PASS 要求至少一条合法报告且至少一条到达 connected +
established。坏拨号字符串、错误状态或未知 PPP 阶段不计
入。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 /
文件错误（含非 UTF-8 文件与无效波特率）。

## elv1-tlv-check.py

```sh
python3 tools/elv1-tlv-check.py --file tlv-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-tlv-check.py --file tlv-log.txt
python3 tools/elv1-tlv-check.py --port /dev/ttyUSB0 --duration 10
```

Round 68 的 `elv1-tlv` 验证用：解析 `ELV1-TLV` / `TLV`
行。报告形式要求记录类型（octet / int / bool / list）、
长度（int 1..8、bool 恰为 1、list >= 1）与合法 OBIS
（六组 `a-b:c.d.e*f` 每组 0..255，或 4..6 组点分形式），
支持 `type=`/`length=`（或 `len=`）/`obis=` 与可选
`header=`（高 2 位须与类型一致，低 6 位须等于长度或为
`0x3F` 扩展编码）/`value=`；十六进制转储形式（空格分隔
或连续）则重跑 TLV 遍历：头字节高 2 位为类型、低 6 位
为长度，`0x3F` 转入扩展长度（各字节累加低 6 位，至
`0x40` 续位清零），list 按元素计数递归遍历子记录，且必
须包含一条长度为 6 的 octet 记录作为 OBIS。坏类型、截
断长度（扩展长度或载荷不足）、坏 OBIS 或无 OBIS 记录不
计入。退出码：`0` 有（PASS）、`1` 无（FAIL）、`2` 端口 /
文件错误（含非 UTF-8 文件与无效波特率）。

## elv1-obis-check.py

```sh
python3 tools/elv1-obis-check.py --file obis-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-obis-check.py --file obis-log.txt
python3 tools/elv1-obis-check.py --port /dev/ttyUSB0 --duration 10
```

Round 69 的 `elv1-obis` 验证用：解析 `ELV1-OBIS` / `OBIS`
行。报告形式要求 `obis=`（或 `code=`）、`name=`（或
`register=` / `reg=`）、`unit=`、`value=` 四个字段，OBIS
须命中已知寄存器表（功率 `1-0:1.7.0*255` / `1-0:2.7.0*255`、
能量 `1-0:1.8.0*255` / `1-0:2.8.0*255`、电压 `32/52/72.7.0`、
电流 `31/51/71.7.0`，接受规范 SML 形式、去掉 `*255` 的形式
与三组点分形式），名称须为该寄存器的别名之一，单位须精确
等于 Wh / W / V / A，值须为有限数且落在寄存器范围内
（能量 0..9999999999 Wh、功率 0..100000 W、电压 0..300 V、
电流 0..200 A）。未知寄存器、坏单位、名称不符、缺字段或
越界值都会使整轮 FAIL。退出码：`0` 有（PASS）、`1` 无
（FAIL）、`2` 端口 / 文件错误（含非 UTF-8 文件与无效波特率）。

## elv1-crc-check.py

```sh
python3 tools/elv1-crc-check.py --file crc-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-crc-check.py --file crc-log.txt
python3 tools/elv1-crc-check.py --port /dev/ttyUSB0 --duration 10
```

Round 70 的 `elv1-crc` 验证用：解析 `ELV1-CRC` / `CRC`
行。三种形式：标注报告（`length=` / `len=`、`computed=` /
`calc=`、`expected=` / `received=`、`result=` / `status=`，
计算值与期望值须一致且与 ok/fail 结果相符）、计数摘要
（`ok=` / `fail=`）、十六进制转储（空格分隔或连续字节，
对除尾部两字节外重算 CRC16-CCITT：多项式 `0x1021`、初值
`0x0000`、非反射、无最终异或，与尾部小端 CRC 比较）。
长度为 0、CRC 不匹配、结果与 CRC 一致性不符、坏十六进制
或缺字段都会使整轮 FAIL。退出码：`0` 有（PASS）、`1` 无
（FAIL）、`2` 端口 / 文件错误（含非 UTF-8 文件与无效波特率）。

## elv1-frame-check.py

```sh
python3 tools/elv1-frame-check.py --file frame-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-frame-check.py --file frame-log.txt
python3 tools/elv1-frame-check.py --port /dev/ttyUSB0 --duration 10
```

Round 71 的 `elv1-frame` 验证用：解析 `ELV1-FRAME` / `FRAME`
行。报告形式要求起始标记（`1B 1B 1B 1B 01`）、结束标记
（`1B 1B 1B 1B 1A`）与帧长（大于 0），支持
`start=`/`end=`/`length=`（或 `start_marker=` / `frame_start=`、
`end_marker=` / `frame_end=`、`len=` / `frame_length=`）形式与
裸状态词形式（`start ok end ok length 42`），标记值可用
ok/pass/valid 等词或完整十六进制序列；十六进制转储形式
（空格分隔或连续字节，可带 `data=` 前缀）则在字节流中定位
第一个起始标记与其后的第一个结束标记，帧长为两标记间（含
标记）的字节数，且两标记之间至少有一字节。缺起始标记、缺
结束标记、标记不符或帧长为 0 都会使整轮 FAIL。退出码：`0`
有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误（含非
UTF-8 文件与无效波特率）。

## elv1-rate-check.py

```sh
python3 tools/elv1-rate-check.py --file rate-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-rate-check.py --file rate-log.txt
python3 tools/elv1-rate-check.py --port /dev/ttyUSB0 --duration 10
```

Round 72 的 `elv1-rate` 验证用：解析 `ELV1-RATE` / `RATE`
行。报告形式要求滑动窗口（秒，大于 0）、窗口内 telegram
数（非负整数）、到达速率（非负，且须与 `count / window`
一致，容差为相对 1% / 绝对 0.01）与丢弃数（非负整数），
支持 `window=` / `count=` / `rate=` / `dropped=`（或
`window_s=` / `window_sec=` / `window_seconds=`、
`telegram_count=` / `telegrams=` / `total=`、`rate_per_s=` /
`telegrams_per_s=` / `tps=`、`drops=` / `dropped_count=`）
形式与裸字段形式（`window 10 count 42 rate 4.2 dropped 3`）。
窗口为 0、计数为负、速率越界（与 `count / window` 不一致
或为负）或缺字段都会使整轮 FAIL。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误（含非 UTF-8 文件与
无效波特率 / 时长）。

## elv1-log-check.py

```sh
python3 tools/elv1-log-check.py --file log-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-log-check.py --file log-log.txt
python3 tools/elv1-log-check.py --port /dev/ttyUSB0 --duration 10
```

Round 73 的 `elv1-log` 验证用：解析 `ELV1-LOG` / `LOG`
行。报告形式要求到达时间戳（有限数值，且大于等于 0）、
OBIS 码（SML 六组形式 `a-b:c.d.e*f` 各组 0..255，或
3..6 组点分形式，可带 `(unit)` 后缀）与已记录计数
（整数，范围 0..100000），支持 `timestamp=` / `obis=` /
`count=`（或 `ts=` / `time=` / `uptime=` / `elapsed=`、
`code=`、`entries=` / `total=` / `n=` / `event_count=`）
形式与裸字段形式（`timestamp 12345 obis 1.8.0 count 3`）。
负时间戳、坏 OBIS、计数越界（小于 0 或大于 100000）或缺
字段都会使整轮 FAIL。退出码：`0` 有（PASS）、`1` 无
（FAIL）、`2` 端口 / 文件错误（含非 UTF-8 文件与无效波特率
/ 时长）。

## elv1-stats-check.py

```sh
python3 tools/elv1-stats-check.py --file stats-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-stats-check.py --file stats-log.txt
python3 tools/elv1-stats-check.py --port /dev/ttyUSB0 --duration 10
```

Round 74 的 `elv1-stats` 验证用：解析 `ELV1-STATS` / `STATS`
行。报告形式要求窗口长度（秒，大于 0）、窗口内 telegram 计数
（非负整数）与该窗口 OBIS 值统计的 min / max / sum（有限数值，
且 min 不大于 max；sum 须落在 `[count * min, count * max]`
内，count 为 0 时 sum 须为 0），可选 OBIS 码（SML 六组形式
`a-b:c.d.e*f` 各组 0..255，或 3..6 组点分形式），支持
`window=` / `count=` / `min=` / `max=` / `sum=`（或
`window_s=` / `window_sec=` / `window_seconds=`、
`telegram_count=` / `telegrams=` / `total=`、
`minimum=` / `min_value=`、`maximum=` / `max_value=`、
`total_sum=` / `sum_value=`、`obis=` / `code=`）形式与裸字段
形式（`window 60 count 3 min 100 max 300 sum 600`）。负计数、
min 大于 max、sum 越界或缺字段都会使整轮 FAIL。退出码：`0`
有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误（含非 UTF-8
文件与无效波特率 / 时长）。

## elv1-avg-check.py

```sh
python3 tools/elv1-avg-check.py --file avg-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-avg-check.py --file avg-log.txt
python3 tools/elv1-avg-check.py --port /dev/ttyUSB0 --duration 10
```

Round 75 的 `elv1-avg` 验证用：解析 `ELV1-AVG` / `AVG`
行。报告形式要求滑动窗口长度（秒，大于 0）、窗口内样本
计数（非负整数）与该窗口 OBIS 值滚动均值（有限数值），
可选 min / max（有限数值，min 不大于 max，均值须落在
`[min, max]` 内）、sum（须满足 `mean == sum / count`，
count 为 0 时 mean 与 sum 须为 0）与 OBIS 码（SML 六组
形式 `a-b:c.d.e*f` 各组 0..255，或 3..6 组点分形式），
支持 `window=` / `count=` / `mean=`（或 `window_s=` /
`window_sec=` / `window_seconds=`、`sample_count=` /
`samples=` / `telegrams=` / `total=`、`avg=` / `average=`、
`minimum=` / `min_value=`、`maximum=` / `max_value=`、
`total_sum=` / `sum_value=`、`obis=` / `code=`）形式与裸
字段形式（`window 60 count 3 mean 200`）。窗口为 0、负
计数、均值越界（低于 min、高于 max、与 `sum / count` 不
一致）或缺字段都会使整轮 FAIL。退出码：`0` 有（PASS）、
`1` 无（FAIL）、`2` 端口 / 文件错误（含非 UTF-8 文件与无效波特率
/ 时长）。

## elv1-peak-check.py

```sh
python3 tools/elv1-peak-check.py --file peak-log.txt --dry-run   # 默认：打印检查意图
python3 tools/elv1-peak-check.py --file peak-log.txt
python3 tools/elv1-peak-check.py --port /dev/ttyUSB0 --duration 10
```

Round 76 的 `elv1-peak` 验证用：解析 `ELV1-PEAK` / `PEAK`
行。报告形式要求峰值 OBIS 值（有限数值，不小于 0）、
峰值发生时间戳（有限数值，落在 `[0, 9223372036854775807]`
即有符号 64 位范围内）与 OBIS 码（SML 六组形式
`a-b:c.d.e*f` 各组 0..255，或 3..6 组点分形式），支持
`peak=` / `timestamp=` / `obis=`（或 `peak_value=` /
`value=`、`ts=` / `time=` / `uptime=` / `elapsed=` /
`timestamp_us=` / `timestamp_ms=`、`code=`）形式与裸字段
形式（`peak 400 timestamp 1700000000 obis 1.8.0`）。负峰值、
时间戳越界、坏 OBIS 或缺字段都会使整轮 FAIL。退出码：`0`
有（PASS）、`1` 无（FAIL）、`2` 端口 / 文件错误（含非 UTF-8
文件与无效波特率 / 时长）。

## 边界

- `build/`、固件二进制、vendor SDK 不进 git（见根 `.gitignore`）。
- 脚本只封装命令，不替代操作者的烧录 / 复位动作。

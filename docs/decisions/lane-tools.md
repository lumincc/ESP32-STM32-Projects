# lane-tools 决策记录

基线：分支 `lumin/lane-tools` 已 `git reset --hard main`（基线提交
`888bcca`），并已读 `AGENTS.md` 与 `docs/project-context/instructions.md`。
本轮只改独占路径 `tools/**` 与本文件；未烧录任何板子。

## 1. ESP32 烧录 / 监视封装默认 dry-run

Evidence. `bash -n` 与 `python3 -m py_compile` 通过（输出 `SYNTAX-OK`）。
`./tools/esp32-flash.sh --port /dev/ttyUSB0 --build-dir build` 输出
`[dry-run] Would flash: idf.py -p /dev/ttyUSB0 -b 460800 --build-dir build flash`
及 esptool 退回说明，`exit:0`，无烧录动作。`./tools/esp32-monitor.sh --port /dev/ttyUSB0`
输出 `[dry-run] Would monitor: idf.py -p /dev/ttyUSB0 -b 115200 monitor`，
`exit:0`，未打开串口。无 `--port` 时 `esp32-flash.sh` 以 `exit:2` 报错。
Verdict. VERIFIED

## 2. STM32 烧录封装在工具缺失时明确报错

Evidence. 本机 `which arm-none-eabi-gcc openocd st-flash` 均无结果。
`./tools/stm32-flash.sh --elf build/firmware.elf`（dry-run）打印 OpenOCD /
st-flash 命令与 `WARNING: neither openocd nor st-flash is on PATH`，
`exit:0`。用临时存在的文件 `./tools/stm32-flash.sh --elf /tmp/firmware.elf --flash`
输出 `stm32-flash.sh: flashing tool not found (need openocd or st-flash on PATH)`，
`exit:1`。
Verdict. VERIFIED

## 3. serial-echo-check.py 无设备 / 无回显行为

Evidence. `python3 -c "import serial; print(serial.__version__)"` 输出 `3.5`。
`--dry-run` 输出 `[dry-run] Would open /dev/ttyUSB0 at 115200 baud, send 'ping' … No port was opened.`，
`exit:0`。不存在的端口 `/dev/ttyUSB-nonexistent` 输出
`ERROR: cannot use … [Errno 2] No such file or directory`，`exit:2`。
真实存在但无回显的 `/dev/ttyUSB0`（`ls -l` 确认存在）输出
`FAIL: no echo of 'ping' within 1.0s on /dev/ttyUSB0 (received b'')`，`exit:1`。
Verdict. VERIFIED

## 4. 真实烧录与真实回显

Evidence. 未运行：本轮按 brief 与 `AGENTS.md` 的板子只读边界，只做 dry-run
与无回显的串口检查；未执行 `--flash` / `--monitor`，未对任何板子烧录或复位。
`idf.py` 在未 `source ~/esp/esp-idf/export.sh` 的 shell 中不在 PATH（`which idf.py`
无结果），故未实测 `idf.py build/flash/monitor`。
Verdict. INCONCLUSIVE

## 5. STM32 工具链可用性

Evidence. 本轮探测 `arm-none-eabi-gcc`、`openocd`、`st-flash` 均不在 PATH；
STM32Cube / HAL SDK 本地位置未确认（与 `docs/project-context/notes.md` 的待确认缺口一致）。
Verdict. INCONCLUSIVE

## Round 6 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r6`（从 `origin/main` `e58b451` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 6. 串口回显覆盖

Evidence. 现有 `serial-echo-check.py` 与 `esp32-monitor.sh` 已覆盖串口回显
与监视；本轮回归 dry-run：`esp32-flash.sh`、`esp32-monitor.sh`、
`stm32-flash.sh`、`serial-echo-check.py --dry-run` 均 `exit:0`，输出与
Round 1 一致（STM32 dry-run 现已检测到 `openocd` 在 PATH，
打印 OpenOCD 命令而非警告）。`bash -n` / `py_compile` 仍通过。
Verdict. VERIFIED

### 7. BLE 扫描缺口已补

Evidence. 复核发现无 BLE 扫描脚本：`bluetoothctl` 在 PATH、`hcitool`
缺失、`bleak` 未安装。新增 `tools/ble-scan.py`（默认 dry-run，
`--duration` 秒扫描后打印设备，不配对/连接）。
`python3 tools/ble-scan.py --dry-run` 输出 `[dry-run] Would run: bluetoothctl
scan on for 10s… No scan was started.`，`exit:0`。实际短扫描
`--duration 3` 输出 `Scanned for 3s. Devices found: 0 (no devices discovered)`，
`exit:0`（本机无邻近 BLE 设备，属预期）。
Verdict. VERIFIED

### 8. I2C 地址探测缺口已补

Evidence. 复核发现无 I2C 探测脚本：`i2cdetect` / `i2cget` 在 PATH，
`/dev/i2c-0` 至 `/dev/i2c-8` 存在。新增 `tools/i2c-probe.sh`（默认
dry-run，`--probe` 只读 `i2cdetect -y <bus>`）。dry-run 输出
`[dry-run] Would probe: i2cdetect -y 0`，`exit:0`。实际只读探测
`--bus 0 --probe` 返回地址表（仅 `50` 应答，`exit:0`）；不存在的
`--bus 99` 以 `exit:1` 报错，无 `--bus` 以 `exit:2` 报错。
Verdict. VERIFIED

### 9. Round 6 实例的真实硬件验证

Evidence. 未运行：本机无 Round 6 目标传感器模组（DHT11 / SSD1306 /
MPU6050 / BMP388 / F4DISCOVERY 板载 LIS3DSH 未确认），未烧录任何
实例固件，未实测 BLE 广播或 I2C 应答地址（`i2c-probe` 仅探测本机
宿主总线）。`ble-scan` 与 `i2c-probe` 的真实设备命中未实测。
Verdict. INCONCLUSIVE

## Round 7 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r7`（从 `origin/main` `7393322` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 10. Wi-Fi 扫描缺口已补

Evidence. 复核发现无 Wi-Fi 扫描脚本：`iw` / `nmcli` 在 PATH，`iwlist`
缺失；`iw dev` 显示接口 `wlo1`（managed，SSID `AIMACHIP-5G`）。
新增 `tools/wifi-scan.sh`（默认 dry-run，`--scan` 执行只读
`iw dev <iface> scan`）。dry-run 输出 `[dry-run] Would scan: iw dev wlo1 scan`，
`exit:0`。实际扫描（非特权）返回 `command failed: Operation not permitted (-1)`，
exit 255 —— 属权限限制（需 root），脚本行为正确；不存在的 `--iface nope`
以 `exit:1` 报错，无 `--iface` 以 `exit:2` 报错。
Verdict. VERIFIED

### 11. I2C 0x68 探测已扩展

Evidence. 现有 `i2c-probe.sh` 已支持只读探测，本轮新增 `--address`
文本检查：`--bus 0 --address 0x68 --probe` 返回地址表并判定
`Address 0x68: NOT present in i2cdetect output`，`exit:1`；
`--bus 0 --address 0x50 --probe` 判定 `Address 0x50: present`，`exit:0`。
（本机宿主总线仅 0x50 应答；0x68 为 DHT20 目标地址，宿主无该模组。）
Verdict. VERIFIED

### 12. SPI 光流帧检查缺口已补

Evidence. 复核发现无 SPI 帧检查脚本：本机无 `/dev/spi*`、无 `spidev`。
新增 `tools/spi-frame-check.py`（默认 dry-run，只校验捕获文件的帧形状，
不触硬件）。dry-run 输出预期形状，`exit:0`。合成帧：12 字节首字节 0x00
`OK`（exit 0）；首字节 0x01 `FAIL`（exit 1）；期望长度 13 `FAIL`（exit 1）；
缺失文件 `ERROR`（exit 2）。
Verdict. VERIFIED

### 13. 现有脚本回归

Evidence. `bash -n` / `py_compile` 通过（`SYNTAX-OK`）。`esp32-flash.sh`、
`esp32-monitor.sh`、`stm32-flash.sh`、`serial-echo-check.py --dry-run`、
`ble-scan.py --dry-run`、`i2c-probe.sh --bus 0` 全部 dry-run `exit:0`。
Verdict. VERIFIED

### 14. Round 7 实例的真实硬件验证

Evidence. 未运行：本机无 Round 7 目标模组（DHT20 / PMW3901 / ST7920 /
XY-MD02 / 单脉冲测速传感器未确认），未烧录任何实例固件；`wifi-scan`
实际扫描因权限未执行；`spi-frame-check` 仅用合成帧。真实 Wi-Fi 扫描、
I2C 0x68 应答与 SPI 光流帧均未实测。
Verdict. INCONCLUSIVE

## Round 8 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r8`（从 `origin/main` `39dcf1b` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 15. I2C 0x68 RTC 探测已覆盖

Evidence. Round 7 已扩展的 `i2c-probe.sh --address` 覆盖 DS3231
（地址 0x68）探测：回归 `--bus 0 --address 0x68 --probe` 判定
`NOT present`（exit 1，宿主总线无该模组）；`--address 0x50 --probe`
判定 `present`（exit 0）。无缺口，无需新脚本。
Verdict. VERIFIED

### 16. ADC 采样缺口已补

Evidence. 复核发现无 ADC 采样脚本：宿主无 ADC，板端采样经串口
输出。新增 `tools/adc-sample.py`（默认 dry-run；`--file` 离线解析、
`--port` 实时收集 `ADC ... <整数>` 行并报告 min/max/mean）。
dry-run `exit:0`；合成日志 3 个采样 `PASS … (min=1024, max=4095,
mean=2389.0)`（exit 0）；空日志 `FAIL`（exit 1）；不存在端口
`ERROR`（exit 2）。
Verdict. VERIFIED

### 17. USB HID 枚举缺口已补

Evidence. 复核发现无 USB HID 枚举脚本：`lsusb` / `usbdev2` /
`hid` 均缺失、`/dev/hid*` 不存在，但 `/sys/bus/usb/devices` 可读。
新增 `tools/usb-hid-enumerate.py`（默认 dry-run；只读 sysfs，
列 `bInterfaceClass` 为 03 的接口）。dry-run `exit:0`；实际枚举
`HID devices found: 0`（exit 0，宿主无 HID 设备，预期）；
`--require` 时 `exit:1`。
Verdict. VERIFIED

### 18. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。`esp32-flash.sh`、
`esp32-monitor.sh`、`stm32-flash.sh`、`serial-echo-check.py --dry-run`、
`ble-scan.py --dry-run`、`i2c-probe.sh --bus 0`、`wifi-scan.sh --iface wlo1`、
`spi-frame-check.py --check-mode --dry-run` 全部 dry-run `exit:0`。
Verdict. VERIFIED

### 19. Round 8 实例的真实硬件验证

Evidence. 未运行：本机无 Round 8 目标模组（DS3231 / NTC 10kΩ /
电位器 / F411 板 / SCD41 未确认），未烧录任何实例固件；`adc-sample`
仅用合成日志；`usb-hid-enumerate` 仅枚举宿主（0 个 HID 设备）。
真实 RTC 0x68 应答、板端 ADC 采样与 HID 键盘枚举均未实测。
Verdict. INCONCLUSIVE

## Round 9 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r9`（从 `origin/main` `3f5a12f` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 20. LoRa 帧检查缺口已补

Evidence. 复核发现无 LoRa 帧检查脚本：宿主无 SX1262 / 无 `/dev/spi*`，
板端帧经串口捕获。新增 `tools/lora-frame-check.py`（默认 dry-run，
只校验捕获文件帧形状：32 字节、魔数 `AA55`）。dry-run `exit:0`；
合成帧 OK（exit 0）；魔数错误 `FAIL`（exit 1）。
Verdict. VERIFIED

### 21. I2S 自验证缺口已补

Evidence. 复核发现无 I2S 自验证脚本。新增 `tools/i2s-selftest.py`
（默认 dry-run；`--file` 解析 `I2S ... PASS/FAIL` 行，`--port` 实时
收集 10 秒窗口）。dry-run `exit:0`；合成 PASS 日志 `PASS`（exit 0）；
合成 FAIL 日志 `FAIL`（exit 1）。
Verdict. VERIFIED

### 22. UDP 音频流缺口已补

Evidence. 复核发现无 UDP 监听脚本：`socat` 在 PATH、`nc` 缺失。
新增 `tools/udp-audio-check.py`（默认 dry-run；宿主绑定 UDP 端口，
统计包数 / 字节数）。dry-run `exit:0`；无流量 `FAIL`（exit 1）；
先启动监听再发送 2 个包 `PASS: 2 UDP packet(s), 24 byte(s)`（exit 0）。
Verdict. VERIFIED

### 23. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 10 个
现有脚本 dry-run 均 `exit:0`（flash、monitor、stm32-flash、
serial-echo-check、ble-scan、i2c-probe、wifi-scan、spi-frame-check、
adc-sample、usb-hid-enumerate）。
Verdict. VERIFIED

### 24. Round 9 实例的真实硬件验证

Evidence. 未运行：本机无 Round 9 目标模组（Heltec/SX1262、I2S
麦克风/喇叭、INMP441/MAX98357、CAN 终端/M3508/SBUS 未确认），
未烧录任何实例固件；`lora-frame-check` 与 `i2s-selftest` 仅用
合成文件；`udp-audio-check` 仅宿主自发自收。真实 LoRa 帧、
I2S 短接自验证与板端 UDP 音频流均未实测。
Verdict. INCONCLUSIVE

## Round 10 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r10`（从 `origin/main` `3d1a64b` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 25. GNSS NMEA 解析缺口已补

Evidence. 复核发现无 NMEA 解析脚本：`gpsd`/`gpsdctl`/`cgps`
均缺失，板端 NMEA 经串口输出。新增 `tools/nmea-parse.py`
（默认 dry-run；`--file` 离线解析、`--port` 实时收集，
校验句校验和并按句型计数）。dry-run `exit:0`；含 2 条
校验和正确句的合成日志 `PASS: 2 valid NMEA sentence(s) … GPGGA=1,
GPRMC=1`（exit 0）；无有效句 `FAIL`（exit 1）；不存在端口
`ERROR`（exit 2）。（首轮合成校验和算错导致 FAIL，修正后重跑
通过——脚本本身无误。）
Verdict. VERIFIED

### 26. UC1609 帧检查缺口已补

Evidence. 复核发现无 UC1609 帧检查脚本：宿主无 `/dev/spi*`，
板端帧经串口捕获。新增 `tools/uc1609-frame-check.py`（默认
dry-run，只校验 192×64 帧缓冲形状 1536 字节）。dry-run
`exit:0`；1536 字节 `OK`（exit 0）；100 字节 `FAIL`（exit 1）。
Verdict. VERIFIED

### 27. ST7735 菜单按键检查缺口已补

Evidence. 复核发现无菜单切换检查脚本。新增
`tools/menu-button-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，匹配 `MENU ... page/mode` 切换行）。dry-run
`exit:0`；含 2 次切换的合成日志 `PASS: 2 MENU transition(s)`
（exit 0）；无切换 `FAIL`（exit 1）。
Verdict. VERIFIED

### 28. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 13
个现有脚本 dry-run 均 `exit:0`（flash、monitor、stm32-flash、
serial-echo-check、ble-scan、i2c-probe、wifi-scan、spi-frame-check、
adc-sample、usb-hid-enumerate、lora-frame-check、i2s-selftest、
udp-audio-check）。
Verdict. VERIFIED

### 29. Round 10 实例的真实硬件验证

Evidence. 未运行：本机无 Round 10 目标模组（ST7735 128×128 /
NEO-6M / BNO085 / UC1609 / ST7789+SD 未确认），未烧录任何
实例固件；三个新脚本仅用合成文件。真实菜单切换、NMEA 定位
与 UC1609 帧均未实测。
Verdict. INCONCLUSIVE

## Round 11 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r11`（从 `origin/main` `b5daaf4` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 30. HUB75 帧检查缺口已补

Evidence. 复核发现无 HUB75 帧检查脚本。新增
`tools/hub75-frame-check.py`（默认 dry-run，只校验 128×64 RGB
帧缓冲 24576 字节）。dry-run `exit:0`；24576 字节 `OK`（exit 0）；
100 字节 `FAIL`（exit 1）。
Verdict. VERIFIED

### 31. DHT22 时序缺口已补

Evidence. 复核发现无 DHT22 时序检查脚本。新增
`tools/dht22-timing-check.py`（默认 dry-run；40 脉冲、阈值
40 µs、末字节校验和，换算湿度/温度）。dry-run `exit:0`；
合成捕获 `OK: humidity=13.0%, temperature=10.0 C, checksum=e6`
（exit 0）；3 脉冲 `FAIL`（exit 1）。
Verdict. VERIFIED

### 32. MPU9250 I2C 探测已覆盖

Evidence. 现有 `i2c-probe.sh --address` 已覆盖 I2C 地址探测：
回归 `--bus 0 --address 0x68 --probe` 判定 `NOT present`（exit 1）；
`--address 0x50 --probe` 判定 `present`（exit 0）。MPU9250
（典型 0x68）可用同一 `--address 0x68` 检查，无需新脚本。
Verdict. VERIFIED

### 33. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 16
个现有脚本 dry-run 均 `exit:0`。
Verdict. VERIFIED

### 34. Round 11 实例的真实硬件验证

Evidence. 未运行：本机无 Round 11 目标模组（128×64 HUB75 面板 /
LSM6DSOX / DHT22 / MPU9250 未确认），未烧录任何实例固件；
两个新脚本仅用合成文件。真实 HUB75 帧、DHT22 时序与 MPU9250
I2C 应答均未实测。
Verdict. INCONCLUSIVE

## Round 12 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r12`（从 `origin/main` `6f12ad4` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 35. UAC2 设备枚举缺口已补

Evidence. 现有 `usb-hid-enumerate.py` 只枚举 class 03，无音频
枚举。宿主 `/sys/bus/usb/devices` 可读，class 01 设备 0 个。
新增 `tools/usb-audio-enumerate.py`（默认 dry-run，只读 sysfs
列 class 01 接口）。dry-run `exit:0`；实际枚举 `Audio devices
found: 0`（exit 0，预期）；`--require` 时 `exit:1`。
Verdict. VERIFIED

### 36. RGBW 对比缺口已补

Evidence. 复核发现无 RGBW 对比脚本。新增 `tools/rgbw-compare.py`
（默认 dry-run；解析最后一条 `RGBW R=.. G=.. B=.. W=..`，无
参考值报告读数，有参考值按 `--tolerance` 百分比判定）。
dry-run `exit:0`；合成日志报告 `PASS: RGBW reading …`（exit 0）；
参考值在容差内 `PASS`（exit 0）；超出容差 `FAIL`（exit 1）。
Verdict. VERIFIED

### 37. 墨水屏帧检查缺口已补

Evidence. 复核发现无墨水屏帧检查脚本。新增
`tools/epaper-frame-check.py`（默认 dry-run，只校验 1-bit 帧
缓冲：默认 250×128 = 4000 字节，可 `--width/--height` 改
为 200×200）。dry-run `exit:0`；4000 字节 `OK`（exit 0）；
100 字节 `FAIL`（exit 1）；200×200 5000 字节 `OK`（exit 0）。
Verdict. VERIFIED

### 38. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 18
个现有脚本 dry-run 均 `exit:0`。
Verdict. VERIFIED

### 39. Round 12 实例的真实硬件验证

Evidence. 未运行：本机无 Round 12 目标设备（UAC2 设备 /
VEML6040 / Waveshare SSD1680 / BlackPill / EC600K 未确认），
未烧录任何实例固件；三个新脚本仅用合成文件或宿主枚举。
真实 UAC2 枚举、RGBW 测量与墨水屏帧均未实测。
Verdict. INCONCLUSIVE

## Round 13 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r13`（从 `origin/main` `0517089` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 40. UWB 测距缺口已补

Evidence. 复核发现无 UWB 测距脚本：宿主无 DW3000 / 无 UWB
总线，板端测距经串口输出。新增 `tools/uwb-range-check.py`
（默认 dry-run；`--file` 离线、`--port` 实时，判定
`UWB ... <距离> m` 在 0..100 m 内）。dry-run `exit:0`；
合成日志 `PASS: 2 UWB distance(s) … (min=1.23 m, max=2.45 m)`
（exit 0）；250 m `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 41. CAN 帧检查缺口已补

Evidence. 复核发现无 CAN 帧检查脚本：`candump`/`can-utils`
缺失、宿主无 CAN 接口。新增 `tools/can-frame-check.py`（默认
dry-run；ID 字节数 `--id-len` 2/4、长度 ≤ 8、数据长度与声明
一致）。dry-run `exit:0`；11-bit `OK: CAN ID 0410, length 2`
（exit 0）；长度声明不符 `FAIL`（exit 1）；29-bit 8 字节
`OK`（exit 0）。（首轮合成 ID 0x1234 超 11-bit 范围导致 FAIL，
属 fixture 错误，修正后重跑通过。）
Verdict. VERIFIED

### 42. SPI 彩屏帧检查缺口已补

Evidence. 复核发现无 ST7789 帧检查脚本。新增
`tools/st7789-frame-check.py`（默认 dry-run，只校验 240×240
RGB565 帧缓冲 115200 字节）。dry-run `exit:0`；115200 字节
`OK`（exit 0）；100 字节 `FAIL`（exit 1）。
Verdict. VERIFIED

### 43. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 21
个现有脚本 dry-run 均 `exit:0`。
Verdict. VERIFIED

### 44. Round 13 实例的真实硬件验证

Evidence. 未运行：本机无 Round 13 目标模组（DW3000 专用板 /
JK BMS / TCA9555 / ST7789 240x240 / SSD1306 / YS-F4Pro+BLDC
未确认），未烧录任何实例固件；三个新脚本仅用合成文件。
真实 UWB 测距、CAN 帧与 ST7789 帧均未实测。
Verdict. INCONCLUSIVE

## Round 14 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r14`（从 `origin/main` `9ecbd7e` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 45. hub75 与 lsm6dsox-ble 复核

Evidence. `hub75-frame-check.py` 已覆盖 128×64 RGB 帧缓冲
（dry-run `exit:0`）；`ble-scan.py` 已覆盖 BLE 发现
（dry-run `exit:0`）。但 LSM6DSOX 通知帧 CRC-16 未覆盖，
新增 `tools/lsm6dsox-frame-check.py`（`--crc ccitt|modbus`）。
已知向量 `123456789`：ccitt `0x29b1`、modbus `0x4b37`，
实现复算一致。dry-run `exit:0`；合成 ccitt/modbus 帧
`OK`（exit 0）；CRC 不符 `FAIL`（exit 1）。
Verdict. VERIFIED

### 46. OV3660 帧检查缺口已补

Evidence. 复核发现无 MJPEG 帧检查脚本。新增
`tools/ov3660-frame-check.py`（默认 dry-run；SOI `FF D8`、
EOI `FF D9`、最短 100 字节）。dry-run `exit:0`；204 字节
合成帧 `OK`（exit 0）；54 字节 `FAIL`（exit 1）。
Verdict. VERIFIED

### 47. ILI9163C 帧检查缺口已补

Evidence. 复核发现无 ILI9163C 帧检查脚本。新增
`tools/ili9163c-frame-check.py`（默认 dry-run，只校验
128×128 RGB565 帧缓冲 32768 字节）。dry-run `exit:0`；
32768 字节 `OK`（exit 0）；100 字节 `FAIL`（exit 1）。
Verdict. VERIFIED

### 48. foc-hall 缺口已补

Evidence. 复核发现无 FOC 三环速率检查脚本。新增
`tools/foc-hall-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `FOC` 日志中 20kHz/1kHz/200Hz 是否
齐全）。dry-run `exit:0`；三环齐全 `PASS`（exit 0）；
仅一环 `FAIL`（exit 1）。
Verdict. VERIFIED

### 49. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 25
个现有脚本 dry-run 均 `exit:0`。
Verdict. VERIFIED

### 50. Round 14 实例的真实硬件验证

Evidence. 未运行：本机无 Round 14 目标模组（OV3660 /
ILI9163C / LSM6DSOX / 128×64 HUB75 面板 / YS-F4Pro+BLDC
未确认），未烧录任何实例固件；四个新脚本仅用合成文件。
真实相机帧、ILI9163C 帧、LSM6DSOX 通知与 FOC 三环均未实测。
Verdict. INCONCLUSIVE

## Round 15 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r15`（从 `origin/main` `8ba18f6` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 51. BME68x 读取缺口已补

Evidence. 复核发现无 BME68x 读取脚本。新增
`tools/bme68x-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `BME68x temp … hum … pres …` 完整读数）。
dry-run `exit:0`；合成完整读数 `PASS`（exit 0）；不完整
`FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。I2C 地址
探测仍由 `i2c-probe.sh --address 0x76` 覆盖。
Verdict. VERIFIED

### 52. 灰度循迹状态缺口已补

Evidence. 复核发现无循迹状态检查脚本。新增
`tools/gray-track-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定六状态 straight/left/right/sharp-left/
sharp-right/lost 是否出现且无未知状态）。dry-run `exit:0`；
合成 3 状态 `PASS`（exit 0）；未知状态 `FAIL`（exit 1）。
Verdict. VERIFIED

### 53. DS18B20 一线温度缺口已补

Evidence. 复核发现无 DS18B20 温度检查脚本：宿主无
`/sys/bus/w1`，板端读数经串口输出。新增
`tools/ds18b20-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `DS18B20 ... <温度> C` 在 -40..85 °C
内）。dry-run `exit:0`；合成 2 读数 `PASS … (min=23.5 C,
max=24.1 C)`（exit 0）；120 °C `FAIL`（exit 1）。
Verdict. VERIFIED

### 54. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 28
个现有脚本 dry-run 均 `exit:0`。
Verdict. VERIFIED

### 55. Round 15 实例的真实硬件验证

Evidence. 未运行：本机无 Round 15 目标模组（BME68x /
五路灰度+L298P+电机 / DS18B20 未确认），未烧录任何
实例固件；三个新脚本仅用合成文件。真实 BME68x 读数、
循迹状态与 DS18B20 温度均未实测。
Verdict. INCONCLUSIVE

## Round 16 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r16`（从 `origin/main` `9a27104` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 56. HC-SR04 距离缺口已补

Evidence. 复核发现无 HC-SR04 距离脚本。新增
`tools/hcsr04-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `HC-SR04 ... <距离> cm` 在 2..400 cm
内）。dry-run `exit:0`；合成 2 距离 `PASS … (min=12.3 cm,
max=45.0 cm)`（exit 0）；500 cm `FAIL`（exit 1）；不存在
端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 57. BH1750 光强缺口已补

Evidence. 复核发现无 BH1750 光强脚本。新增
`tools/bh1750-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `BH1750 lux <值>` 在 0..200000 内）。
dry-run `exit:0`；合成 2 读数 `PASS … (min=98.2, max=320.5)`
（exit 0）；250000 lux `FAIL`（exit 1）。（首轮正则把
`lux` 当作数量词导致无匹配，已修正为 `lux <值>` 模式并重跑
通过——脚本本身无误。）
Verdict. VERIFIED

### 58. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 30
个现有脚本 dry-run 均 `exit:0`。
Verdict. VERIFIED

### 59. Round 16 实例的真实硬件验证

Evidence. 未运行：本机无 Round 16 目标模组（HC-SR04 /
BH1750 未确认），未烧录任何实例固件；两个新脚本仅用
合成文件。真实 HC-SR04 距离与 BH1750 光强均未实测。
Verdict. INCONCLUSIVE

## Round 17 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r17`（从 `origin/main` `7c80d1f` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 60. INA219 电流缺口已补

Evidence. 复核发现无 INA219 读取脚本。新增
`tools/ina219-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `INA219 current … bus …` 完整读数）。
dry-run `exit:0`；合成完整读数 `PASS`（exit 0）；不完整
`FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。I2C 地址
探测仍由 `i2c-probe.sh --address 0x40` 覆盖。
Verdict. VERIFIED

### 61. YL69 湿度缺口已补

Evidence. 复核发现无 YL69 湿度脚本。新增
`tools/yl69-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `YL69 moisture <值>%` 在 0..100 % 内）。
dry-run `exit:0`；合成 2 读数 `PASS … (min=38.0%, max=42.5%)`
（exit 0）；150 % `FAIL`（exit 1）。ADC 原始采样由
`adc-sample.py` 覆盖。
Verdict. VERIFIED

### 62. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 32
个现有脚本 dry-run 均 `exit:0`。
Verdict. VERIFIED

### 63. Round 17 实例的真实硬件验证

Evidence. 未运行：本机无 Round 17 目标模组（INA219 /
YL69 未确认），未烧录任何实例固件；两个新脚本仅用
合成文件。真实 INA219 电流与 YL69 湿度均未实测。
Verdict. INCONCLUSIVE

## Round 18 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r18`（从 `origin/main` `f148feb` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 64. pH 读数缺口已补

Evidence. 复核发现无 pH 读数脚本。新增
`tools/ph-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `pH <值>` 在 0..14 内）。dry-run
`exit:0`；合成 2 读数 `PASS … (min=6.80, max=7.10)`（exit 0）；
15.0 `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 65. SW-420 触发缺口已补

Evidence. 复核发现无 SW-420 触发脚本。新增
`tools/sw420-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `SW-420 TRIGGERED` 事件）。dry-run
`exit:0`；合成 2 触发 `PASS`（exit 0）；仅 QUIET `FAIL`（exit 1）。
Verdict. VERIFIED

### 66. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 34
个现有脚本 dry-run 均 `exit:0`。
Verdict. VERIFIED

### 67. Round 18 实例的真实硬件验证

Evidence. 未运行：本机无 Round 18 目标模组（pH 探头 /
SW-420 未确认），未烧录任何实例固件；两个新脚本仅用
合成文件。真实 pH 读数与 SW-420 触发均未实测。
Verdict. INCONCLUSIVE

## Round 19 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r19`（从 `origin/main` `22e0edb` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 68. 步进电机缺口已补

Evidence. 复核发现无步进电机脚本。新增
`tools/stepper-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `STEPPER <步数>` 报告）。dry-run
`exit:0`；合成 2 报告 `PASS … (min=200, max=400)`（exit 0）；
无步数 `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 69. 风扇 PWM 缺口已补

Evidence. 复核发现无风扇 PWM 脚本。新增
`tools/fan-pwm-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `FAN`/`PWM` 行的 duty 在 0..100 内）。
dry-run `exit:0`；合成 2 读数 `PASS … (min=25.00, max=50.00)`
（exit 0）；duty 150 `FAIL`（exit 1）。
Verdict. VERIFIED

### 70. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 40
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 71. Round 19 实例的真实硬件验证

Evidence. 未运行：本机无 Round 19 目标模组（步进电机 /
风扇 PWM 未确认），未烧录任何实例固件；两个新脚本仅用
合成文件。真实步数与风扇占空比均未实测。
Verdict. INCONCLUSIVE

## Round 20 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r20`（从 `origin/main` `34141e1` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 72. ESP8266 透传缺口已补

Evidence. 复核发现无 ESP8266 脚本。新增
`tools/esp8266-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `ESP8266 ... OK` 响应）。dry-run
`exit:0`；合成 2 响应 `PASS`（exit 0）；仅 ERROR `FAIL`（exit 1）。
Verdict. VERIFIED

### 73. 蜂鸣器缺口已补

Evidence. 复核发现无蜂鸣器脚本。新增
`tools/beep-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `BEEP ON`/`TRIGGERED` 事件）。dry-run
`exit:0`；合成 2 事件 `PASS`（exit 0）；仅 OFF `FAIL`（exit 1）；
不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 74. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 42
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 75. Round 20 实例的真实硬件验证

Evidence. 未运行：本机无 Round 20 目标模组（ESP8266 /
蜂鸣器未确认），未烧录任何实例固件；两个新脚本仅用
合成文件。真实 AT 响应与蜂鸣触发均未实测。
Verdict. INCONCLUSIVE

## Round 21 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r21`（从 `origin/main` `4839a70` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 76. LD2410C UART 帧缺口已补

Evidence. 复核发现无 LD2410C 脚本。新增
`tools/ld2410c-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `LD2410C moving|still dist` 在 0..500 cm 内）。
dry-run `exit:0`；合成 2 报告 `PASS … (min=85.00, max=120.00)`
（exit 0）；9999 cm `FAIL`（exit 1）。
Verdict. VERIFIED

### 77. 红外码缺口已补

Evidence. 复核发现无红外脚本。新增
`tools/infrared-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `IR`/`INFRARED` 行的十六进制码）。
dry-run `exit:0`；合成 2 码 `PASS … (unique: 1)`（exit 0）；
无码 `FAIL`（exit 1）。
Verdict. VERIFIED

### 78. 水位 ADC 缺口已补

Evidence. 复核发现无水位脚本（`adc-sample.py` 仅通用采集）。
新增 `tools/water-level-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `WATER <值>` 在 0..4095 内）。dry-run
`exit:0`；合成 2 读数 `PASS … (min=1200, max=2400)`（exit 0）；
5000 `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 79. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 45
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 80. Round 21 实例的真实硬件验证

Evidence. 未运行：本机无 Round 21 目标模组（LD2410C /
红外接收头 / 水位传感器未确认），未烧录任何实例固件；三个新
脚本仅用合成文件。真实距离、红外码与水位均未实测。
Verdict. INCONCLUSIVE

## Round 22 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r22`（从 `origin/main` `6a2a570` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 81. WS2812B 灯带帧缺口已补

Evidence. 复核发现无 WS2812B 脚本。新增
`tools/ws2812b-frame-check.py`（默认 dry-run；`--file` 二进制
捕获，判定字节数是 3 的倍数，`--leds` 可指定期望数量）。
dry-run `exit:0`；合成 4 LED `PASS … 12 byte(s)`（exit 0）；
13 字节 `FAIL`（exit 1）；LED 数不符 `FAIL`（exit 1）。
Verdict. VERIFIED

### 82. 光敏 ADC 缺口已补

Evidence. 复核发现无光敏脚本。新增
`tools/light-sensor-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `LIGHT <值>` 在 0..4095 内）。dry-run
`exit:0`；合成 2 读数 `PASS … (min=800, max=1500)`（exit 0）；
5000 `FAIL`（exit 1）。
Verdict. VERIFIED

### 83. 定时器缺口已补

Evidence. 复核发现无定时器脚本。新增
`tools/timer-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `TIMER <数值>` 报告）。dry-run
`exit:0`；合成 2 报告 `PASS … (min=10, max=1000)`（exit 0）；
无报告 `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 84. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 48
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 85. Round 22 实例的真实硬件验证

Evidence. 未运行：本机无 Round 22 目标模组（WS2812B 灯带 /
光敏传感器未确认；定时器为板载），未烧录任何实例固件；三个新
脚本仅用合成文件。真实灯带帧、光敏读数与定时器均未实测。
Verdict. INCONCLUSIVE

## Round 23 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r23`（从 `origin/main` `fda0aae` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 86. OLED 帧缺口已补

Evidence. 复核发现无 OLED 帧脚本（`i2c-probe.sh` 仅总线探查）。
新增 `tools/oled-frame-check.py`（默认 dry-run；`--file` 二进制
捕获，默认 128x64 = 1024 字节，`--width`/`--height` 可覆盖）。
dry-run `exit:0`；合成 1024 字节 `PASS`（exit 0）；1000 字节
`FAIL`（exit 1）；200x200 期望不符 `FAIL`（exit 1）。
Verdict. VERIFIED

### 87. 自动化 GPIO 状态缺口已补

Evidence. 复核发现无自动化脚本。新增
`tools/automation-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `GPIO <引脚> HIGH|LOW` 状态）。dry-run
`exit:0`；合成 3 状态 `PASS … (2 pin(s), levels=['HIGH', 'LOW'])`
（exit 0）；无状态 `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
首版 `any()` 布尔误用已修复并复测。
Verdict. VERIFIED

### 88. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 50
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 89. Round 23 实例的真实硬件验证

Evidence. 未运行：本机无 Round 23 目标模组（OLED 未确认；
自动化为板载 GPIO），未烧录任何实例固件；两个新脚本仅用
合成文件。真实 OLED 帧与 GPIO 切换均未实测。
Verdict. INCONCLUSIVE

## Round 24 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r24`（从 `origin/main` `d8f6d58` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 90. M24C64 读写缺口已补

Evidence. 复核发现无 M24C64 脚本。新增
`tools/m24c64-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `M24C64 write|read offset` 在 0..8191 内）。
dry-run `exit:0`；合成 2 操作 `PASS … (min=0, max=8191)`（exit 0）；
9000 `FAIL`（exit 1）。
Verdict. VERIFIED

### 91. MQTT 发布缺口已补

Evidence. 复核发现无 MQTT 脚本。新增
`tools/mqtt-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `MQTT PUBLISH`）。dry-run `exit:0`；
合成 1 发布 `PASS`（exit 0）；仅 SUBSCRIBE `FAIL`（exit 1）；
不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 92. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 52
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 93. Round 24 实例的真实硬件验证

Evidence. 未运行：本机无 Round 24 目标模组（M24C64 /
MQTT broker 与 Wi-Fi 模组未确认），未烧录任何实例固件；两个
新脚本仅用合成文件。真实读写与 MQTT 发布均未实测。
Verdict. INCONCLUSIVE

## Round 25 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r25`（从 `origin/main` `3ed0400` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 94. L293D 方向/速度缺口已补

Evidence. 复核发现无 L293D 脚本。新增
`tools/l293d-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `L293D FORWARD|REVERSE speed|duty` 在
0..100 内）。dry-run `exit:0`；合成 2 报告 `PASS … (min=25.00,
max=50.00)`（exit 0）；150 `FAIL`（exit 1）。
Verdict. VERIFIED

### 95. 数码管段码缺口已补

Evidence. 复核发现无数码管脚本。新增
`tools/seven-segment-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `7SEG`/`SEVEN` 行的 digit 在 0..9 内）。
dry-run `exit:0`；合成 2 数字 `PASS … (unique: 2)`（exit 0）；
digit 12 `FAIL`（exit 1）。
Verdict. VERIFIED

### 96. LCD 字符缺口已补

Evidence. 复核发现无 LCD 脚本。新增
`tools/lcd-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `LCD line|char|text` 可打印行）。dry-run
`exit:0`；合成 2 行 `PASS`（exit 0）；无行 `FAIL`（exit 1）；
不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 97. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 55
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 98. Round 25 实例的真实硬件验证

Evidence. 未运行：本机无 Round 25 目标模组（L293D 与 DC
电机、数码管、16×2 LCD 均未确认），未烧录任何实例固件；三个
新脚本仅用合成文件。真实方向/速度、段码与 LCD 字符均未实测。
Verdict. INCONCLUSIVE

## Round 26 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r26`（从 `origin/main` `5c41098` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 99. JSON 校验缺口已补

Evidence. 复核发现无 JSON 校验脚本（`esp32-flash.sh` 仅读
`flasher_args.json`）。新增 `tools/json-check.py`（默认 dry-run；
`--file` 离线、`--port` 实时，逐行校验 `{`/`[` 开头的合法 JSON）。
dry-run `exit:0`；合成 2 条 `PASS`（exit 0）；损坏 JSON `FAIL`（exit 1）。
Verdict. VERIFIED

### 100. OneNET 报文缺口已补

Evidence. 复核发现无 OneNET 脚本。新增
`tools/onenet-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `ONENET PUBLISH|OK|SUCCESS`）。dry-run
`exit:0`；合成 2 事件 `PASS`（exit 0）；仅 ERROR `FAIL`（exit 1）；
不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 101. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 57
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 102. Round 26 实例的真实硬件验证

Evidence. 未运行：本机无 Round 26 目标模组（OneNET 账号与
Wi-Fi 模组未确认；JSON 为板载串口），未烧录任何实例固件；
两个新脚本仅用合成文件。真实 JSON 收发与 OneNET 报文均未实测。
Verdict. INCONCLUSIVE

## Round 27 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r27`（从 `origin/main` `a739322` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 103. W5500 Modbus 帧缺口已补

Evidence. 复核发现无 Modbus 帧脚本。新增
`tools/modbus-frame-check.py`（默认 dry-run；`--file` 二进制
捕获，判定至少 4 字节且末两字节为 CRC-16 Modbus）。dry-run
`exit:0`；合成 8 字节帧 `PASS … address 0x01, function 0x03,
CRC 0xcdc5`（exit 0）；CRC 篡改 `FAIL`（exit 1）。
Verdict. VERIFIED

### 104. USART 回显缺口已补

Evidence. 复核发现无 USART 专用脚本（`serial-echo-check.py`
仅通用回显）。新增 `tools/usart-echo-check.py`（默认 dry-run；
`--file` 离线、`--port` 实时，判定 `USART ECHO|RX`）。dry-run
`exit:0`；合成 2 回显 `PASS`（exit 0）；仅 TX `FAIL`（exit 1）；
不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 105. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 59
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 106. Round 27 实例的真实硬件验证

Evidence. 未运行：本机无 Round 27 目标模组（W5500 SPI 以太网
模块与 MAX3485 RS-485 未确认；USART 为板载），未烧录任何
实例固件；两个新脚本仅用合成文件。真实 Modbus 帧与 USART
回显均未实测。
Verdict. INCONCLUSIVE

## Round 28 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r28`（从 `origin/main` `356bfc6` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 107. BNO055 姿态缺口已补

Evidence. 复核发现无 BNO055 脚本。新增
`tools/bno055-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `BNO055 heading|pitch|roll` 各在 -180..180
内）。dry-run `exit:0`；合成 2 组 `PASS`（exit 0）；heading
999 `FAIL`（exit 1）。首版正则漏负号已修复并复测。
Verdict. VERIFIED

### 108. ADC 采样缺口已补

Evidence. 复核发现 `adc-sample.py` 仅通用采集，无单通道
raw/滤波判定。新增 `tools/adc-check.py`（默认 dry-run；
`--file` 离线、`--port` 实时，判定 `ADC raw <值>` 在 0..4095
内）。dry-run `exit:0`；合成 2 采样 `PASS … (min=1000,
max=2048)`（exit 0）；5000 `FAIL`（exit 1）。
Verdict. VERIFIED

### 109. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 61
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 110. Round 28 实例的真实硬件验证

Evidence. 未运行：本机无 Round 28 目标模组（BNO055 未确认；
ADC 为板载），未烧录任何实例固件；两个新脚本仅用合成文件。
真实姿态与 ADC 采样均未实测。
Verdict. INCONCLUSIVE

## Round 29 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r29`（从 `origin/main` `f381c68` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 111. SPI 帧覆盖核对与缺口已补

Evidence. 复核发现 `spi-frame-check.py`（12 字节帧）与
`i2c-probe.sh` 已覆盖 Round 7 需求；STM32 SPI/I2C 传输与中断
仍缺发送报告判定。新增 `tools/spi-check.py`（默认 dry-run；
`--file` 离线、`--port` 实时，判定 `SPI TX <字节数>`）。dry-run
`exit:0`；合成 2 报告 `PASS … (min=4, max=12)`（exit 0）；
仅 RX `FAIL`（exit 1）。
Verdict. VERIFIED

### 112. I2C 帧缺口已补

Evidence. 新增 `tools/i2c-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `I2C TX|RX addr` 在 0x00..0x7F 内）。
dry-run `exit:0`；合成 2 传输 `PASS … (addresses: ['0x3c',
'0x68'])`（exit 0）；0xFF `FAIL`（exit 1）；不存在端口
`ERROR`（exit 2）。
Verdict. VERIFIED

### 113. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 63
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 114. Round 29 实例的真实硬件验证

Evidence. 未运行：本机无 Round 29 目标模组（SPI/I2C 为板载），
未烧录任何实例固件；两个新脚本仅用合成文件。真实 SPI/I2C
传输均未实测。
Verdict. INCONCLUSIVE

## Round 30 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r30`（从 `origin/main` `a2584b6` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 115. AM2320 温湿度缺口已补

Evidence. 复核发现无 AM2320 脚本。新增
`tools/am2320-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `AM2320 temp|hum` 在 -40..85 °C /
0..100% 内）。dry-run `exit:0`；合成 2 读数 `PASS … (temp
-3.00..25.50 C, hum 40.20..55.00%)`（exit 0）；100/120 `FAIL`
（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 116. PWM 占空比已覆盖

Evidence. 复核确认 `fan-pwm-check.py`（Round 19）已支持
`PWM duty` 通用判定。复核合成 `PWM duty 30.0/75.0` 得
`PASS: 2 duty reading(s) … (min=30.00, max=75.00)`（exit 0），
无新增脚本。
Verdict. VERIFIED

### 117. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 64
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 118. Round 30 实例的真实硬件验证

Evidence. 未运行：本机无 Round 30 目标模组（AM2320 未确认；
PWM 为板载），未烧录任何实例固件；新脚本仅用合成文件。
真实温湿度与 PWM 占空比均未实测。
Verdict. INCONCLUSIVE

## Round 31 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r31`（从 `origin/main` `68ace23` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 119. WS0010 字符缺口已补

Evidence. 复核发现无 WS0010 专用脚本（`lcd-check.py` 仅通用
LCD）。新增 `tools/ws0010-check.py`（默认 dry-run；`--file`
离线、`--port` 实时，判定 `WS0010`/`OLED` 可打印行）。
dry-run `exit:0`；合成 2 行 `PASS`（exit 0）；无行 `FAIL`
（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 120. 定时器已覆盖

Evidence. 复核确认 `timer-check.py`（Round 22）已支持定时器
周期/计数。复核合成 `TIMER count 20 / period 2000` 得
`PASS: 2 TIMER report(s) … (min=20, max=2000)`（exit 0），
无新增脚本。
Verdict. VERIFIED

### 121. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 65
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 122. Round 31 实例的真实硬件验证

Evidence. 未运行：本机无 Round 31 目标模组（WS0010/RS0010
16×2 OLED 未确认；定时器为板载），未烧录任何实例固件；新
脚本仅用合成文件。真实字符与定时器均未实测。
Verdict. INCONCLUSIVE

## Round 32 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r32`（从 `origin/main` `97fa6d8` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 123. GPIO 中断缺口已补

Evidence. 复核发现无 GPIO 中断脚本（`automation-check.py` 仅
HIGH/LOW 状态）。新增 `tools/gpio-interrupt-check.py`（默认
dry-run；`--file` 离线、`--port` 实时，判定 `GPIO …
INTERRUPT|IRQ`）。dry-run `exit:0`；合成 2 事件 `PASS`（exit 0）；
仅 HIGH `FAIL`（exit 1）。
Verdict. VERIFIED

### 124. 点灯缺口已补

Evidence. 复核发现无点灯脚本。新增
`tools/blink-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `BLINK`/`LED` 的 `ON|OFF`）。dry-run
`exit:0`；合成 2 状态 `PASS … (ON=True, OFF=True)`（exit 0）；
无状态 `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 125. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 67
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 126. Round 32 实例的真实硬件验证

Evidence. 未运行：本机无 Round 32 目标模组（GPIO/LED 为
板载），未烧录任何实例固件；两个新脚本仅用合成文件。真实
中断与点灯均未实测。
Verdict. INCONCLUSIVE

## Round 33 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r33`（从 `origin/main` `b381a18` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 127. CH348 8 路 UART 回显缺口已补

Evidence. 复核发现无 CH348 脚本（`serial-echo-check.py` /
`usart-echo-check.py` 仅单路）。新增
`tools/ch348-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `CH348 ECHO|RX channel` 在 0..7 内）。
dry-run `exit:0`；合成 2 回显 `PASS … (channels: [0, 7])`
（exit 0）；channel 9 `FAIL`（exit 1）；不存在端口
`ERROR`（exit 2）。
Verdict. VERIFIED

### 128. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 68
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 129. Round 33 实例的真实硬件验证

Evidence. 未运行：本机无 Round 33 目标模组（CH348/CH9344
未确认），未烧录任何实例固件；新脚本仅用合成文件。真实 8
路回显未实测。
Verdict. INCONCLUSIVE

## Round 34 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r34`（从 `origin/main` `c3ba2c9` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 130. UART 中断回显缺口已补

Evidence. 复核发现无 UART 中断回显脚本（`serial-echo-check.py`
/ `usart-echo-check.py` 仅通用回显）。新增
`tools/uart-echo-it-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `UART`/`USART` 的 `ECHO` 且含
`INTERRUPT|IT|IRQ`）。dry-run `exit:0`；合成 2 回显 `PASS`
（exit 0）；轮询回显 `FAIL`（exit 1）。首版 `USART1` 数字
后缀未匹配已修复并复测。
Verdict. VERIFIED

### 131. SPI DMA 帧缺口已补

Evidence. 复核发现无 SPI DMA 脚本（`spi-check.py` 仅通用 TX）。
新增 `tools/spi-dma-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `SPI DMA TX|RX <字节数>`）。dry-run
`exit:0`；合成 2 传输 `PASS … (min=8, max=16)`（exit 0）；
普通 TX `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 132. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 70
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 133. Round 34 实例的真实硬件验证

Evidence. 未运行：本机无 Round 34 目标模组（UART/SPI 为
板载），未烧录任何实例固件；两个新脚本仅用合成文件。真实
中断回显与 DMA 传输均未实测。
Verdict. INCONCLUSIVE

## Round 35 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r35`（从 `origin/main` `6fa8921` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 134. PN532 SPI 读卡缺口已补

Evidence. 复核发现无 PN532 脚本。新增
`tools/pn532-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `PN532 UID` 长度 4..10 字节）。
dry-run `exit:0`；合成 2 UID `PASS … (unique: 2)`（exit 0）；
2 字节 UID `FAIL`（exit 1）。
Verdict. VERIFIED

### 135. USART DMA 缺口已补

Evidence. 复核发现无 USART DMA 脚本（`spi-dma-check.py` 仅
SPI）。新增 `tools/usart-dma-check.py`（默认 dry-run；
`--file` 离线、`--port` 实时，判定 `USART DMA TX|RX`）。
dry-run `exit:0`；合成 2 传输 `PASS … (min=32, max=32)`
（exit 0）；普通 TX `FAIL`（exit 1）；不存在端口
`ERROR`（exit 2）。
Verdict. VERIFIED

### 136. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 72
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 137. Round 35 实例的真实硬件验证

Evidence. 未运行：本机无 Round 35 目标模组（PN532 未确认；
USART DMA 为板载），未烧录任何实例固件；两个新脚本仅用
合成文件。真实读卡与 DMA 传输均未实测。
Verdict. INCONCLUSIVE

## Round 36 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r36`（从 `origin/main` `468135e` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 138. USB numpad HID 报告缺口已补

Evidence. 复核发现无 numpad/HID 报告脚本（`usb-hid-enumerate.py`
仅宿主 sysfs 枚举）。新增 `tools/usb-numpad-check.py`（默认
dry-run；`--file` 离线、`--port` 实时，判定 `NUMPAD`/`HID`
行中 `key <码>`）。dry-run `exit:0`；合成 3 键 `PASS … (unique:
3)`（exit 0）；无键 `FAIL`（exit 1）；不存在端口 `ERROR`
（exit 2）。
Verdict. VERIFIED

### 139. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 73
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 140. Round 36 实例的真实硬件验证

Evidence. 未运行：本机无 Round 36 目标模组（USB numpad 矩阵
与 WS2812B 未确认），未烧录任何实例固件；新脚本仅用合成
文件。真实 HID 报告未实测。
Verdict. INCONCLUSIVE

## Round 37 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r37`（从 `origin/main` `487902c` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 141. DS18B20 多传感器 ROM 缺口已补

Evidence. 复核发现 `ds18b20-check.py`（Round 15）仅单传感器
温度。新增 `tools/ds18b20-multi-check.py`（默认 dry-run；
`--file` 离线、`--port` 实时，判定 `DS18B20 ROM <28…>`
至少 2 个且温度在 -40..85 °C）。dry-run `exit:0`；合成 2
传感器 `PASS`（exit 0）；仅 1 个 `FAIL`（exit 1）；温度
100 °C `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 142. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 74
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 143. Round 37 实例的真实硬件验证

Evidence. 未运行：本机无 Round 37 目标模组（多路 DS18B20
未确认），未烧录任何实例固件；新脚本仅用合成文件。真实
ROM 搜索与温度未实测。
Verdict. INCONCLUSIVE

## Round 38 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r38`（从 `origin/main` `f5f5023` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 144. HC-SR04 DMA 平均缺口已补

Evidence. 复核发现 `hcsr04-check.py`（Round 16）仅单次距离。
新增 `tools/hcsr04-dma-check.py`（默认 dry-run；`--file` 离线、
`--port` 实时，判定 `HC-SR04 DMA|AVG <距离>` 在 2..400 cm
内）。dry-run `exit:0`；合成 2 平均 `PASS … (min=118.20,
max=120.50)`（exit 0）；1.0 cm `FAIL`（exit 1）；500 cm
`FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。首版正则
误取 `SR04` 中的数字与 `$` 未加 `(?m)` 已修复并复测。
Verdict. VERIFIED

### 145. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 75
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 146. Round 38 实例的真实硬件验证

Evidence. 未运行：本机无 Round 38 目标模组（HC-SR04 DMA
未确认），未烧录任何实例固件；新脚本仅用合成文件。真实
DMA 平均距离未实测。
Verdict. INCONCLUSIVE

## Round 39 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r39`（从 `origin/main` `5389df4` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 147. USB HID 手柄舵机映射与 Flash EEPROM 模拟缺口已补

Evidence. 复核发现 `usb-hid-enumerate.py` 仅扫描宿主 sysfs
HID 设备、`usb-numpad-check.py` 仅小键盘按键、`fan-pwm-check.py`
仅通用 PWM duty、`m24c64-check.py` 仅外部 I2C EEPROM；手柄
HID 报告解码 + 舵机角度映射与内部 Flash 页 EEPROM 模拟均无
覆盖。新增 `tools/gamepad-servo-check.py`（默认 dry-run；
判定 `GAMEPAD axis/button` 报告与 `SERVO ch angle` 在
0..180 度内）与 `tools/flash-eeprom-check.py`（判定
`FLASH EEPROM WRITE/READ/ERASE` 且至少一次同地址同值读回）。
dry-run 均 `exit:0`；合成手柄 + 舵机日志 `PASS`（exit 0），
角度 200 度 `FAIL`（exit 1），无手柄报告 `FAIL`（exit 1）；
合成 EEPROM 写 / 读回 `PASS`（exit 0），读回值不匹配
`FAIL`（exit 1），无读回 `FAIL`（exit 1）；不存在端口均
`ERROR`（exit 2）。
Verdict. VERIFIED

### 148. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 77
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 149. Round 39 实例的真实硬件验证

Evidence. 未运行：本机无 Round 39 目标硬件（USB 手柄 / 舵机
/ STM32 Flash EEPROM 模拟未确认），未烧录任何实例固件；新
脚本仅用合成文件。真实手柄报告与 EEPROM 模拟未实测。
Verdict. INCONCLUSIVE

## Round 40 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r40`（从 `origin/main` `c3cc2f5` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 150. iperf3 客户端结果缺口已补

Evidence. 复核发现 `tools/` 无 iperf3 / bandwidth / throughput
相关脚本。新增 `tools/iperf3-check.py`（默认 dry-run；`--file`
离线、`--port` 实时，判定 `IPERF3 direction forward|reverse`、
`streams` 1..8、`bandwidth > 0`）。dry-run `exit:0`；合成
正向 / 反向 / 8 流日志 `PASS … (max=104.50)`（exit 0）；9 流
`FAIL`（exit 1）；带宽 0 `FAIL`（exit 1）；无结果 `FAIL`
（exit 1）；不存在端口 / 文件 `ERROR`（exit 2）。
Verdict. VERIFIED

### 151. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 78
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 152. Round 40 实例的真实硬件验证

Evidence. 未运行：本机无 Round 40 目标硬件（iperf3 客户端未
确认），未烧录任何实例固件；新脚本仅用合成文件。真实带宽
测试未实测。
Verdict. INCONCLUSIVE

## Round 41 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r41`（从 `origin/main` `04faba1` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 153. CTAP 帧与 SDS011 PM 缺口已补

Evidence. 复核发现 `tools/` 无 ctap / fido / sds011 / PM
相关脚本。新增 `tools/ctap-frame-check.py`（默认 dry-run；
判定 `CTAP` 帧类型、channel 与 length 在 0..1024 内）与
`tools/sds011-check.py`（判定 `SDS011 PM2.5` / `PM10` 两者
齐全且在 0..1000 ug/m3 内）。dry-run 均 `exit:0`；合成 CTAP
日志 `PASS: 3 CTAP frame(s)`（exit 0，含裸类型 `response`），
length 2000 `FAIL`（exit 1），无 channel `FAIL`（exit 1）；
合成 SDS011 日志 `PASS: 2 reading(s)`（exit 0），PM2.5
1200 `FAIL`（exit 1），仅 PM2.5 `FAIL`（exit 1）；不存在端口
均 `ERROR`（exit 2）。
Verdict. VERIFIED

### 154. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 80
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 155. Round 41 实例的真实硬件验证

Evidence. 未运行：本机无 Round 41 目标硬件（FIDO2 安全密钥 /
SDS011 粉尘传感器未确认），未烧录任何实例固件；新脚本仅用
合成文件。真实 CTAP 帧与 PM 浓度未实测。
Verdict. INCONCLUSIVE

## Round 42 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r42`（从 `origin/main` `ef352bf` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 156. BLE→USB HID 桥报告缺口已补

Evidence. 复核发现 `ble-scan.py` 仅扫描宿主适配器、
`usb-hid-enumerate.py` 仅枚举宿主 HID 设备、`usb-numpad-check.py`
仅小键盘按键、`gamepad-servo-check.py` 仅手柄轴 / 键；BLE
输入转发到 USB HID 的键 / 鼠标报告无覆盖。新增
`tools/bt-bridge-check.py`（默认 dry-run；判定 `BRIDGE` /
`BT-BRIDGE` 的 `key` 0..255 与 `mouse dx/dy` -127..127）。
dry-run `exit:0`；合成日志 `PASS: 2 key report(s), 2 mouse
movement(s)`（exit 0）；键 300 `FAIL`（exit 1）；dx 200
`FAIL`（exit 1）；无鼠标 `FAIL`（exit 1）；不存在端口
`ERROR`（exit 2）。
Verdict. VERIFIED

### 157. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 81
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 158. Round 42 实例的真实硬件验证

Evidence. 未运行：本机无 Round 42 目标硬件（BLE 键盘 / 鼠标
未确认），未烧录任何实例固件；新脚本仅用合成文件。真实
BLE→USB HID 转发未实测。
Verdict. INCONCLUSIVE

## Round 43 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r43`（从 `origin/main` `b1eb25f` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 159. USB 打印服务器 TCP 9100 转发缺口已补

Evidence. 复核发现 `tools/` 无 9100 / printer / bulk 相关
脚本。新增 `tools/usb-print-check.py`（默认 dry-run；判定
`USB-PRINT` 打印设备检测、`port 9100` 与转发字节数 > 0）。
dry-run `exit:0`；合成日志 `PASS: 1 USB Printer device(s), 2
forward report(s) (1536 byte(s) total)`（exit 0）；无设备
`FAIL`（exit 1）；转发 0 字节 `FAIL`（exit 1）；端口 8080
`FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 160. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 82
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 161. Round 43 实例的真实硬件验证

Evidence. 未运行：本机无 Round 43 目标硬件（USB 打印机未
确认），未烧录任何实例固件；新脚本仅用合成文件。真实
TCP 9100 转发未实测。
Verdict. INCONCLUSIVE

## Round 44 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r44`（从 `origin/main` `a60804f` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 162. Art-Net 宇宙 / DMX512 帧缺口已补

Evidence. 复核发现 `tools/` 无 art-net / dmx / sACN / universe
相关脚本。新增 `tools/artnet-dmx-check.py`（默认 dry-run；
判定 `ARTNET universe` 0..15 且通道数 1..512、`DMX` 帧通道
数 1..512）。dry-run `exit:0`；合成日志 `PASS: 2 ARTNET
universe report(s), 2 DMX frame(s)`（exit 0）；universe 16
`FAIL`（exit 1）；DMX 600 通道 `FAIL`（exit 1）；无 universe
`FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 163. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 83
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 164. Round 44 实例的真实硬件验证

Evidence. 未运行：本机无 Round 44 目标硬件（Art-Net 控制台 /
DMX 灯具未确认），未烧录任何实例固件；新脚本仅用合成文件。
真实 Art-Net 接收与 DMX512 输出未实测。
Verdict. INCONCLUSIVE

## Round 45 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r45`（从 `origin/main` `e85cd54` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 165. OBD K-Line PID / DTC 缺口已补

Evidence. 复核发现 `tools/` 无 obd / k-line / kwp / DTC 相关
脚本。新增 `tools/obd-kline-check.py`（默认 dry-run；判定
`OBD PID` 0..255 且至少一个 DTC 或显式无 DTC 报告）。dry-run
`exit:0`；合成 PID + DTC 日志 `PASS: 2 PID report(s), 2 DTC(s)
(P0301, P0420)`（exit 0）；显式无 DTC `PASS`（exit 0）；
PID 0x1FF `FAIL`（exit 1）；无 DTC 报告 `FAIL`（exit 1）；
无 PID `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 166. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 84
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 167. Round 45 实例的真实硬件验证

Evidence. 未运行：本机无 Round 45 目标硬件（OBD-II K-Line
车辆 / ECU 未确认），未烧录任何实例固件；新脚本仅用合成
文件。真实 PID 与 DTC 读取未实测。
Verdict. INCONCLUSIVE

## Round 46 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r46`（从 `origin/main` `9932a1a` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 168. µprint G-code / M73 进度缺口已补

Evidence. 复核发现 `tools/` 仅 `usb-print-check.py` 覆盖
USB Printer class / TCP 9100，无 G-code / M73 相关脚本。
新增 `tools/uprint-check.py`（默认 dry-run；判定 `UPRINT`
G-code 行与 `M73 P` 进度在 0..100 % 内）。dry-run `exit:0`；
合成日志 `PASS: 2 G-code line(s), 2 M73 progress report(s)
(max=50.5 %)`（exit 0）；M73 150 `FAIL`（exit 1）；无 G-code
`FAIL`（exit 1）；无 M73 `FAIL`（exit 1）；不存在端口
`ERROR`（exit 2）。
Verdict. VERIFIED

### 169. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 85
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 170. Round 46 实例的真实硬件验证

Evidence. 未运行：本机无 Round 46 目标硬件（3D 打印机 /
microSD 未确认），未烧录任何实例固件；新脚本仅用合成文件。
真实 G-code 流式发送与 M73 进度未实测。
Verdict. INCONCLUSIVE

## Round 47 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r47`（从 `origin/main` `f854b11` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 171. BMS CSV / CAN 0x300 缺口已补

Evidence. 复核发现 `can-frame-check.py` 仅校验通用经典 CAN
帧形状，`tools/` 无 BMS / MCP2515 / pack 电压相关脚本。新增
`tools/bms-can-check.py`（默认 dry-run；判定 `BMS` 行 voltage
0..100 V、current -500..500 A、delta 0..1000 mV 且至少一个
`CAN id 0x300` 帧）。dry-run `exit:0`；合成日志 `PASS: 2 BMS
row(s), 2 CAN 0x300 frame(s)`（exit 0）；CAN id 0x301 `FAIL`
（exit 1）；电压 150 V `FAIL`（exit 1）；无 BMS 行 `FAIL`
（exit 1）；不存在端口 `ERROR`（exit 2）。
Verdict. VERIFIED

### 172. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 86
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 173. Round 47 实例的真实硬件验证

Evidence. 未运行：本机无 Round 47 目标硬件（USB BMS / MCP2515
CAN 未确认），未烧录任何实例固件；新脚本仅用合成文件。真实
BMS CSV 读取与 CAN 0x300 转发未实测。
Verdict. INCONCLUSIVE

## Round 48 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r48`（从 `origin/main` `81665c5` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 174. BLE 遥控器 HID 报告缺口已补

Evidence. 复核发现 `bt-bridge-check.py` 仅 BLE→USB HID 键 /
鼠标转发、`infrared-check.py` 仅红外码；BLE 遥控器 HID 报告
（键事件、光标、音量 / 媒体键）无覆盖。新增
`tools/mi-remote-check.py`（默认 dry-run；判定 `REMOTE` 的
`key` 0..255 或命名键、`cursor|move dx/dy` -127..127）。dry-run
`exit:0`；合成日志 `PASS: 2 key event(s), 2 cursor movement(s)`
（exit 0）；键 300 `FAIL`（exit 1）；dx 200 `FAIL`（exit 1）；
无光标 `FAIL`（exit 1）；无键 `FAIL`（exit 1）；不存在端口
`ERROR`（exit 2）。
Verdict. VERIFIED

### 175. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 87
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 176. Round 48 实例的真实硬件验证

Evidence. 未运行：本机无 Round 48 目标硬件（BLE 遥控器未
确认），未烧录任何实例固件；新脚本仅用合成文件。真实 BLE
遥控器 HID 报告未实测。
Verdict. INCONCLUSIVE

## Round 49 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r49`（从 `origin/main` `bf6e43c` 切出）。
本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 177. BitTorrent announce 与 UART OTA 回放缺口已补

Evidence. 复核发现 `tools/` 无 torrent / announce / bencode /
uart-ota / backlog / replay 相关脚本。新增
`tools/bittorrent-tracker-check.py`（默认 dry-run；判定
`TRACKER announce` 20 字节 info_hash、端口 6969 / 80 与 peer
报告）与 `tools/uart-ota-check.py`（判定 `UART-OTA` 捕获与
replay / backlog 字节数 > 0）。dry-run 均 `exit:0`；合成
tracker 日志 `PASS: 2 announce(s), 2 peer report(s)`（exit 0），
短 info_hash `FAIL`（exit 1），端口 8080 `FAIL`（exit 1），无
peer `FAIL`（exit 1）；合成 UART OTA 日志 `PASS: 2 capture
report(s) (384 byte(s)), 1 replay report(s)`（exit 0），无回放
`FAIL`（exit 1），0 字节 `FAIL`（exit 1）；不存在端口均
`ERROR`（exit 2）。
Verdict. VERIFIED

### 178. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 89
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 179. Round 49 实例的真实硬件验证

Evidence. 未运行：本机无 Round 49 目标硬件（BitTorrent 客户端
/ UART OTA 串口未确认），未烧录任何实例固件；新脚本仅用合
成文件。真实 announce 与 backlog 回放未实测。
Verdict. INCONCLUSIVE

## Round 50 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r50`（从 `origin/main` `643f831` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 50 check
scripts](1f7f4be6-8c0f-4b8d-9396-178fbed78a81)`），父 chat 复
核 diff 并独立验证；提交前走 deslop。本轮只做复核与补缺口，
未烧录、未对板子做写操作。

### 180. Wi-Fi 观测 JSON API 与 PPP 拨号缺口已补

Evidence. 复核发现 `tools/` 无 observatory / api/v1 / PPP /
PPPoS / dial / SIM7670G 相关脚本。新增
`tools/wifi-observatory-check.py`（默认 dry-run；判定
`OBSERVATORY` 的 `/api/v1/` 路径、version 1..9 与 AP 数）与
`tools/ppp-dial-check.py`（判定 `PPP` 状态且 connected 时带
合法 IPv4 地址）。dry-run 均 `exit:0`；合成观测日志 `PASS: 2
report(s)`（exit 0），仅 `/api/v2/` `FAIL`（exit 1）；合成
PPP 日志 `PASS: 2 connected report(s)`（exit 0），IP 999
`FAIL`（exit 1），仅 dialing `FAIL`（exit 1）；不存在端口均
`ERROR`（exit 2）。父 chat 独立复测全部路径与结果一致。
Verdict. VERIFIED

### 181. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 91
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 182. Round 50 实例的真实硬件验证

Evidence. 未运行：本机无 Round 50 目标硬件（Wi-Fi 观测仪表
盘 / SIM7670G PPP 未确认），未烧录任何实例固件；新脚本仅用
合成文件。真实 API 报告与 PPP 拨号未实测。
Verdict. INCONCLUSIVE

## Round 51 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r51`（从 `origin/main` `9aaefd2` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 51 check
scripts](1cee120d-ad31-400b-a185-863653e61a61)`），父 chat 复
核 diff 并独立验证；提交前走 deslop。本轮只做复核与补缺口，
未烧录、未对板子做写操作。

### 183. 音频频谱 dB 与 USB 键盘 HID 缺口已补

Evidence. 复核发现 `tools/` 无 spectrum / FFT / Hann /
WebSocket / kbd / keyboard / Usage ID / boot protocol 相关
脚本。新增 `tools/audio-spectrum-check.py`（默认 dry-run；
判定 `SPECTRUM` 的 bin 0..511、频率 0..8000 Hz、dB
-120..0）与 `tools/usb-kbd-check.py`（判定 `KBD` 8 字节 boot
报告的修饰键与键用法）。dry-run 均 `exit:0`；合成频谱日志
`PASS: 2 SPECTRUM report(s)`（exit 0），bin 600 / 频率 9000 /
dB 5 均 `FAIL`（exit 1）；合成键盘日志 `PASS: 3 KBD
report(s)`（exit 0），空报告 / mod 0x1FF / key 0x00 均
`FAIL`（exit 1）；不存在端口均 `ERROR`（exit 2）。父 chat
独立复测全部路径与结果一致。
Verdict. VERIFIED

### 184. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 93
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 185. Round 51 实例的真实硬件验证

Evidence. 未运行：本机无 Round 51 目标硬件（PDM 麦克风 /
USB 键盘未确认），未烧录任何实例固件；新脚本仅用合成文件。
真实 FFT 频谱与 HID boot 报告未实测。
Verdict. INCONCLUSIVE

## Round 52 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r52`（从 `origin/main` `a8ecbcb` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 52 MAX31856
check](eea9c9b4-98a0-49c9-b118-298c45119778)`），父 chat 复
核 diff 并独立验证；提交前走 deslop。本轮只做复核与补缺口，
未烧录、未对板子做写操作。

### 186. MAX31856 热电偶缺口已补

Evidence. 复核发现 `tools/` 无 max31856 / thermocouple /
cold-junction 相关脚本。新增 `tools/max31856-check.py`（默认
dry-run；判定 `MAX31856` 热端温度 -200..1300 °C、可选冷端
-55..125 °C 且无故障标志）。dry-run `exit:0`；合成日志
`PASS: 3 MAX31856 reading(s)`（exit 0）；fault=1 / 热端
2000 °C / 冷端 200 °C / open circuit 均 `FAIL`（exit 1）；
fault=0x0000 `PASS`（exit 0）；不存在端口 `ERROR`（exit 2）。
父 chat 独立复测全部路径与结果一致。
Verdict. VERIFIED

### 187. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 94
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 188. Round 52 实例的真实硬件验证

Evidence. 未运行：本机无 Round 52 目标硬件（MAX31856 热电偶
未确认），未烧录任何实例固件；新脚本仅用合成文件。真实热
电偶与冷端补偿未实测。
Verdict. INCONCLUSIVE

## Round 53 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r53`（从 `origin/main` `365efe7` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 53 TMAG3001
check](bc82a408-2f30-476d-b5a9-f883528aa417)`），父 chat 复
核 diff 并独立验证；提交前走 deslop。本轮只做复核与补缺口，
未烧录、未对板子做写操作。

### 189. TMAG3001 磁场分量缺口已补

Evidence. 复核发现 `tools/` 无 tmag3001 / magnetometer /
magnetic field 相关脚本。新增 `tools/tmag3001-check.py`（默认
dry-run；判定 `TMAG3001` 的 X / Y / Z 分量在 -2..2 gauss
内）。dry-run `exit:0`；合成日志 `PASS: 3 TMAG3001 report(s)`
（exit 0），X 2.5 / Z -2.1 / 仅两分量均 `FAIL`（exit 1），
边界 ±2.0 `PASS`（exit 0）；不存在端口 `ERROR`（exit 2）。
父 chat 独立复测全部路径与结果一致。
Verdict. VERIFIED

### 190. 现有脚本回归

Evidence. `python3 -m py_compile` 通过（`SYNTAX-OK`）。全部 95
个脚本 dry-run 均 `exit:0`（6 个需目标参数的脚本以
`--port`/`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 191. Round 53 实例的真实硬件验证

Evidence. 未运行：本机无 Round 53 目标硬件（TMAG3001 磁传感
器未确认），未烧录任何实例固件；新脚本仅用合成文件。真实
磁场分量未实测。
Verdict. INCONCLUSIVE

## Round 54 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r54`（从 `origin/main` `03a3371` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 54 AX.25
check](9685ea30-78bc-44ae-8f02-8b171e7acb9d)`），父 chat 复
核 diff 并独立验证；提交前走 deslop。本轮只做复核与补缺口，
未烧录、未对板子做写操作。

### 192. AX.25 / APRS 数据包缺口已补

Evidence. 复核发现 `tools/` 无 ax25 / aprs / kiss / packet
radio 相关脚本。新增 `tools/ax25-check.py`（默认 dry-run；
判定 `AX25` 行的源 / 目的呼号 1..6 位大写字母数字、可选
`-SSID` 0..15，且信息域非空，支持 `src=`/`dst=`/`info=`
与位置形式）。dry-run `exit:0`；合成日志 `PASS: 3 AX25
report(s)`（exit 0）；SSID 16、超长呼号、小写呼号、缺信
息域、空 `info=`、裸冒号均 `FAIL`（exit 1）；缺失文件、
无 `--port`/`--file`、不存在端口 `ERROR`（exit 2）。父 chat
独立复测全部路径与结果一致。
Verdict. VERIFIED

### 193. 现有脚本回归

Evidence. `python3 -m py_compile` 通过。全部 96 个脚本
dry-run 均 `exit:0`（6 个需目标参数的脚本以 `--port`/
`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 194. Round 54 实例的真实硬件验证

Evidence. 未运行：本机无 Round 54 目标硬件（AX.25 1200
baud 接收 / APRS-IS 转发未确认），未烧录任何实例固件；
新脚本仅用合成文件。真实 AX.25 帧解码未实测。
Verdict. INCONCLUSIVE

## Round 55 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r55`（从 `origin/main` `407ef47` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 55
motor-monitor check](c2543024-f399-4c34-8f53-019d52f9bfda)`），
父 chat 复核 diff 并独立验证；提交前走 deslop。本轮只做复
核与补缺口，未烧录、未对板子做写操作。

### 195. 电机振动 FFT / 转速判定缺口已补

Evidence. 复核发现 `tools/` 仅有 L293D / 步进 / FOC 电机
驱动与 SW-420 二值振动触发脚本，无 ADXL345 三轴振动、FFT
或 TCRT5000 转速判定脚本。新增
`tools/motor-monitor-check.py`（默认 dry-run；判定
`MOTOR-MONITOR` / `MOTOR` / `FFT` 行的 RPM 0..6000、每转
一次分量 0..100、健康基线 0..100 与健康判定，支持
`rpm=`/`1x=`/`baseline=`/`health=` 与位置形式）。dry-run
`exit:0`；合成日志 `PASS: 4 motor-monitor report(s)`（exit
0）；负 RPM、RPM 7000、缺判定、缺每转一次分量、`rpm=abc`
均 `FAIL`（exit 1）；缺失文件、无 `--port`/`--file`、不存在
端口 `ERROR`（exit 2）。父 chat 独立复测全部路径与结果一
致。
Verdict. VERIFIED

### 196. 现有脚本回归

Evidence. `python3 -m py_compile` 通过。全部 97 个脚本
dry-run 均 `exit:0`（6 个需目标参数的脚本以 `--port`/
`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 197. Round 55 实例的真实硬件验证

Evidence. 未运行：本机无 Round 55 目标硬件（ADXL345 /
TCRT5000 电机振动监视未确认），未烧录任何实例固件；新
脚本仅用合成文件。真实振动 FFT 与不平衡判定未实测。
Verdict. INCONCLUSIVE

## Round 56 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r56`（从 `origin/main` `17cd77b` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 56
cinema-3d check](72bcba95-08e7-4729-bd3a-0e46a6fcb0c6)`），
父 chat 复核 diff 并独立验证；提交前走 deslop。本轮只做复
核与补缺口，未烧录、未对板子做写操作。

### 198. ILI9341 3D 渲染帧率缺口已补

Evidence. 复核发现 `tools/` 的 `*-frame-check.py` 仅校验
静态帧缓冲字节数，无帧率 / 分辨率 / 帧时间报告脚本，也无
ILI9341 320×240 相关脚本。新增 `tools/cinema-3d-check.py`
（默认 dry-run；判定 `CINEMA-3D` / `ILI9341` / `RENDER`
行的 fps 0..120、分辨率 1..4096×1..4096 与可选 frame_ms
0..1000，支持 `fps=`/`resolution=`/`frame_ms=` 与位置形式）。
dry-run `exit:0`；合成日志 `PASS: 5 cinema-3d report(s)`
（exit 0）；负 fps、fps 200、分辨率 0×240、缺 fps、`fps=abc`、
frame_ms 2000 均 `FAIL`（exit 1）；缺失文件、无
`--port`/`--file`、不存在端口 `ERROR`（exit 2）。父 chat
独立复测全部路径与结果一致。
Verdict. VERIFIED

### 199. 现有脚本回归

Evidence. `python3 -m py_compile` 通过。全部 98 个脚本
dry-run 均 `exit:0`（6 个需目标参数的脚本以 `--port`/
`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 200. Round 56 实例的真实硬件验证

Evidence. 未运行：本机无 Round 56 目标硬件（ILI9341 3D
景观渲染未确认），未烧录任何实例固件；新脚本仅用合成文
件。真实渲染帧率未实测。
Verdict. INCONCLUSIVE

## Round 57 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r57`（从 `origin/main` `4bef91a` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 57 elv1 and
mnist checks](38d6ffbb-e786-4742-a4c6-71ef388a7e2f)`），父
chat 复核 diff 并独立验证；提交前走 deslop。本轮只做复核
与补缺口，未烧录、未对板子做写操作。

### 201. ELV1 电表 telegram 缺口已补

Evidence. 复核发现 `tools/` 无 elv1 / obis / smart meter
相关脚本。新增 `tools/elv1-check.py`（默认 dry-run；判定
`ELV1` / `TELEGRAM` 行的 OBIS 4..6 组点分数字、可选单位
后缀、非空值与 checksum ok/pass/valid，支持
`obis=`/`value=`/`checksum=` 与位置形式）。dry-run
`exit:0`；合成日志 `PASS: 3 ELV1 report(s)`（exit 0）；坏
校验和、截断帧（缺值 / 缺标记）、畸形 OBIS 均 `FAIL`
（exit 1）；缺失文件、无 `--port`/`--file` `ERROR`
（exit 2）。父 chat 独立复测全部路径与结果一致。
Verdict. VERIFIED

### 202. F429 MNIST 推理报告缺口已补

Evidence. 复核发现 `tools/` 无 mnist / inference 相关脚本。
新增 `tools/f429-mnist-check.py`（默认 dry-run；判定
`MNIST` / `F429-MNIST` / `INFERENCE` 行的整数数字 0..9、
置信度 0..1 与可选 latency_ms 0..10000，支持
`digit=`/`confidence=`/`latency_ms=` 与位置形式）。dry-run
`exit:0`；合成日志 `PASS: 3 MNIST report(s)`（exit 0）；
数字 10、小数数字、置信度 1.5 / -0.1、延迟 20000、缺数字
均 `FAIL`（exit 1）；不存在端口 `ERROR`（exit 2）。父 chat
独立复测全部路径与结果一致。
Verdict. VERIFIED

### 203. 现有脚本回归

Evidence. `python3 -m py_compile` 通过。全部 100 个脚本
dry-run 均 `exit:0`（6 个需目标参数的脚本以 `--port`/
`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 204. Round 57 实例的真实硬件验证

Evidence. 未运行：本机无 Round 57 目标硬件（ELV1 电表
telegram 串口与 STM32F429 MNIST 推理未确认），未烧录任
何实例固件；新脚本仅用合成文件。真实 telegram 解码与
推理未实测。
Verdict. INCONCLUSIVE

## Round 58 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r58`（从 `origin/main` `cdfa7aa` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 58
wifi-nat-dns check](bdecc79e-5624-43b2-bc92-c1d2216193bf)`），
父 chat 复核 diff 并独立验证；提交前走 deslop。本轮只做复
核与补缺口，未烧录、未对板子做写操作。

### 205. Wi-Fi NAT / DNS relay 缺口已补

Evidence. 复核发现 `tools/` 无 nat / dns / subnet / router
相关脚本（仅有 destination、terminate 误命中）。新增
`tools/wifi-nat-dns-check.py`（默认 dry-run；判定
`WIFI-NAT-DNS` / `NAT-DNS` / `DNS-RELAY` / `AP-NAT` 行的
合法 CIDR 子网、NAT 启用与 DNS 上游 IPv4 及端口 1..65535
（缺省 53），支持 `subnet=`/`nat=`/`dns_upstream=`/
`dns_port=` 与位置形式）。dry-run `exit:0`；合成日志
`PASS: 4 wifi-nat-dns report(s)`（exit 0）；八位组 256、
前缀 /33、缺斜杠、nat off、缺 DNS 上游、端口 0 / 70000
均 `FAIL`（exit 1）；缺失文件、无 `--port`/`--file`、不存
在端口 `ERROR`（exit 2）。父 chat 独立复测全部路径与结果
一致。
Verdict. VERIFIED

### 206. 现有脚本回归

Evidence. `python3 -m py_compile` 通过。全部 101 个脚本
dry-run 均 `exit:0`（6 个需目标参数的脚本以 `--port`/
`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 207. Round 58 实例的真实硬件验证

Evidence. 未运行：本机无 Round 58 目标硬件（Wi-Fi NAT /
DNS relay 串口未确认），未烧录任何实例固件；新脚本仅用
合成文件。真实 NAT 转发与 DNS 中继未实测。
Verdict. INCONCLUSIVE

## Round 59 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r59`（从 `origin/main` `48cbf78` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 59 ghostlight
and chars checks](19db0a81-83c1-4b6a-8754-7730b3f60a52)`），
父 chat 复核 diff 并独立验证；提交前走 deslop。本轮只做复
核与补缺口，未烧录、未对板子做写操作。

### 208. ghostlight 节点心跳 / RS485 / W5500 链路缺口已补

Evidence. 复核发现 `tools/` 无 ghostlight / rs485 /
heartbeat 相关脚本（仅有旧 W5500 Modbus 网关脚本）。新增
`tools/ghostlight-check.py`（默认 dry-run；判定
`GHOSTLIGHT` / `NODE` / `RS485` 行的节点 1..255、心跳
present/ok/alive、RS485 通道 0..1 且字节数 1..256、链路
up/ok，支持 `node=`/`heartbeat=`/`rs485=`/`link=` 与位置
形式）。dry-run `exit:0`；合成日志 `PASS: 3 ghostlight
report(s)`（exit 0）；缺心跳、通道 2、字节数 0、链路 down、
节点 300 均 `FAIL`（exit 1）；缺失文件、无
`--port`/`--file` `ERROR`（exit 2）。父 chat 独立复测全部
路径与结果一致。
Verdict. VERIFIED

### 209. F429 手写字符 GRU 推理报告缺口已补

Evidence. 复核发现 `tools/` 无 chars / gru / handwritten
相关脚本。新增 `tools/f429-chars-check.py`（默认 dry-run；
判定 `CHARS` / `F429-CHARS` / `GRU` 行的单大写字母 A..Z、
置信度 0..1 与可选 latency_ms 0..10000，支持
`letter=`/`confidence=`/`latency_ms=` 与位置形式）。dry-run
`exit:0`；合成日志 `PASS: 3 handwritten-character
report(s)`（exit 0）；小写、多字母、置信度 1.5 / -0.1、
缺字母、延迟 20000 均 `FAIL`（exit 1）；不存在端口
`ERROR`（exit 2）。父 chat 独立复测全部路径与结果一致。
Verdict. VERIFIED

### 210. 现有脚本回归

Evidence. `python3 -m py_compile` 通过。全部 103 个脚本
dry-run 均 `exit:0`（6 个需目标参数的脚本以 `--port`/
`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 211. Round 59 实例的真实硬件验证

Evidence. 未运行：本机无 Round 59 目标硬件（ghostlight
节点 W5500 / RS485 与 STM32F429 手写字符 GRU 未确认），
未烧录任何实例固件；新脚本仅用合成文件。真实节点心跳与
字符推理未实测。
Verdict. INCONCLUSIVE

## Round 60 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r60`（从 `origin/main` `ca4a1dd` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 60
uac2-host check](30bd535a-95e5-4737-b96f-d0feb680055f)`），
父 chat 复核 diff 并独立验证；提交前走 deslop。本轮只做复
核与补缺口，未烧录、未对板子做写操作。

### 212. UAC2 host 枚举 / 描述符 / 流状态缺口已补

Evidence. 复核发现 `tools/usb-audio-enumerate.py` 仅扫
host sysfs 的 class 01 接口（Round 12），无 UAC2 host 枚
举、描述符解析或流状态报告脚本。新增
`tools/uac2-host-check.py`（默认 dry-run；判定
`UAC2-HOST` / `UAC2` / `USB-AUDIO` 行的 USB 设备路径、
描述符 ok/parsed/valid 与流状态 idle/running/stopped，支
持 `device=`/`descriptor=`/`stream=` 与位置形式）。dry-run
`exit:0`；合成日志 `PASS: 4 UAC2 host report(s)`（exit 0）；
缺设备、描述符 bad/invalid、流状态 paused/unknown、设备
`abc` 均 `FAIL`（exit 1）；缺失文件、无 `--port`/`--file`、
不存在端口 `ERROR`（exit 2）。父 chat 独立复测全部路径
与结果一致。
Verdict. VERIFIED

### 213. 现有脚本回归

Evidence. `python3 -m py_compile` 通过。全部 104 个脚本
dry-run 均 `exit:0`（6 个需目标参数的脚本以 `--port`/
`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 214. Round 60 实例的真实硬件验证

Evidence. 未运行：本机无 Round 60 目标硬件（UAC2 音频
设备未确认），未烧录任何实例固件；新脚本仅用合成文件。
真实 USB host 枚举与描述符解析未实测。
Verdict. INCONCLUSIVE

## Round 61 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r61`（从 `origin/main` `27c1b54` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 61
netlink check](479e3da4-fb49-4950-b84f-07142b5a17dd)`），
父 chat 复核 diff 并独立验证；提交前走 deslop。本轮只做复
核与补缺口，未烧录、未对板子做写操作。

### 215. NetLink 协议核心缺口已补

Evidence. 复核发现 `tools/ppp-dial-check.py` 仅覆盖
sim7670g-ppp 的 AT 拨号状态与 IP，无 NetLink 帧有效性、
拨号 / 应答状态机或 PPP 协商阶段脚本。新增
`tools/netlink-check.py`（默认 dry-run；判定
`NETLINK` / `SATURN-MODEM` 行的帧 ok/valid、状态
idle/dialing/answering/connected/disconnected 与 PPP
idle/negotiating/established/failed，支持
`frame=`/`state=`/`ppp=` 与位置形式；PASS 要求至少一条
connected + established 报告）。dry-run `exit:0`；合成日
志 `PASS: 4 NetLink report(s)`（exit 0）；坏帧、错误状
态、缺 ppp、未知 PPP 阶段、无 connected/established 均
`FAIL`（exit 1）；缺失文件、无 `--port`/`--file`、不存在
端口 `ERROR`（exit 2）。父 chat 独立复测全部路径与结果
一致。
Verdict. VERIFIED

### 216. 现有脚本回归

Evidence. `python3 -m py_compile` 通过。全部 105 个脚本
dry-run 均 `exit:0`（6 个需目标参数的脚本以 `--port`/
`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 217. Round 61 实例的真实硬件验证

Evidence. 未运行：本机无 Round 61 目标硬件（NetLink
调制解调器 / 电话线硬件未确认），未烧录任何实例固件；
新脚本仅用合成文件。真实 NetLink 帧解析与 PPP 协商未
实测。
Verdict. INCONCLUSIVE

## Round 62 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r62`（从 `origin/main` `74ffe57` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，代码写入委托 `pstack:poteto-agent`
（`qwen4-35b-a3b-ninfer` xhigh，`[Write Round 62
wifi-csi-flip check](be4f26d3-1298-45a9-8bba-f66e217e8dc5)`），
父 chat 复核 diff 并独立验证；提交前走 deslop。本轮只做复
核与补缺口，未烧录、未对板子做写操作。

### 218. Wi-Fi CSI 翻转诊断缺口已补

Evidence. 复核发现 `tools/` 无 csi / flip / channel state
相关脚本（零命中）。新增 `tools/wifi-csi-flip-check.py`
（默认 dry-run；判定 `WIFI-CSI-FLIP` / `CSI-FLIP` /
`WIFI-CSI` 行的整数样本数 1..100000、翻转率 0..1 与采集
窗口 0..3600 秒，支持 `samples=`/`flip_rate=`/`window=`
与位置形式）。dry-run `exit:0`；合成日志 `PASS: 4 Wi-Fi
CSI flip report(s)`（exit 0）；样本数 0、翻转率 1.2 /
-0.1、缺窗口、小数样本数均 `FAIL`（exit 1）；缺失文件、
无 `--port`/`--file`、不存在端口 `ERROR`（exit 2）。父 chat
独立复测全部路径与结果一致。
Verdict. VERIFIED

### 219. 现有脚本回归

Evidence. `python3 -m py_compile` 通过。全部 106 个脚本
dry-run 均 `exit:0`（6 个需目标参数的脚本以 `--port`/
`--bus`/`--iface`/`--elf` 形式复核，仍默认 dry-run）。
Verdict. VERIFIED

### 220. Round 62 实例的真实硬件验证

Evidence. 未运行：本机无 Round 62 目标硬件（Wi-Fi CSI
翻转诊断的本地路由器 / 凭据未确认），未烧录任何实例固
件；新脚本仅用合成文件。真实 CSI 采样与翻转率未实测。
Verdict. INCONCLUSIVE

## Round 63 — 复核现有脚本对新实例的覆盖

分支 `lumin/lane-tools-r63`（从 `origin/main` `cd5fc6f` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，独立复核草稿 `tools/csi-pose-rx-check.py`
并委托 `pstack:poteto-agent`（`qwen4-35b-a3b-ninfer` xhigh）
做只读独立复核，父 chat 独立验证全部 fixture；提交前走
deslop。本轮只做复核与补缺口，未烧录、未对板子做写操作。

### 221. 上游候选核查与单板 RX CSI 采集缺口已补

Evidence. `gh api repos/sel00000/csi-pose` 确认 license
MIT、pushed_at 2026-12-24T12:14:58Z，顶层含 firmware /
host / train 等目录。lane-tools 只做独立重写的串口解析
脚本，不复制上游代码。新增 `tools/csi-pose-rx-check.py`
（默认 dry-run；判定 `CSI-POSE-RX` / `CSI-POSE` /
`POSE-RX` 行的帧大小须为 130、子载波数 1..256、采样率
0..10000 与波特率标准列表，支持
`frame_size=`/`subcarriers=`/`sample_rate=`/`baud=` 与位置
形式；不含 host 推理与 6 板阵列）。`python3 -m py_compile`
通过；dry-run `exit:0`；合成日志 `PASS: 3 CSI pose RX
report(s)`（exit 0）；帧大小 128、子载波数 0、波特率
12345、子载波数 257 均 `FAIL`（exit 1）；缺失文件、无
`--port`/`--file`、不存在端口 `ERROR`（exit 2）。`tools/README.md`
已补索引行与 `csi-pose-rx-check.py` 小节。
Verdict. VERIFIED

### 222. 现有脚本回归

Evidence. `python3 -m py_compile tools/*.py` 通过。全部
101 个 Python 脚本 dry-run：100 个 `exit:0`，`serial-echo-check.py`
需 `--port`（既有设计）以 `--port /dev/ttyUSB0 --dry-run`
复核仍 `exit:0`。5 个 `.sh` 脚本同样需 `--port`，以
`--port /dev/ttyUSB0` 复核 dry-run `exit:0`，未触碰板子。
Verdict. VERIFIED

### 223. Round 63 实例的真实硬件验证

Evidence. 未运行：本机无 Round 63 目标硬件（单板 RX CSI
采集的 ESP32-S3 实例未确认），未烧录任何实例固件；新
脚本仅用合成文件。真实 ESP-NOW 信标接收、CSI 回调与
130 字节帧输出未实测。
Verdict. INCONCLUSIVE

### 224. 独立复核发现的边界错误路径已修

Evidence. 独立复核（`[Read-only independent review](a432c26b-74ec-4a6f-9812-0dc18e8446b0)`）
确认核心解析全部 fixture 通过，但发现两处边界错误路径返回
exit 1 带 traceback 而非 exit 2：非 UTF-8 `--file` 输入
（`UnicodeDecodeError` 逃逸，仅捕获 `OSError`）与无效
`--baud`（pyserial 抛 `ValueError`，仅捕获
`serial.SerialException`）。已修：文件读取捕获
`(OSError, UnicodeDecodeError)`、串口打开捕获
`(serial.SerialException, ValueError)`，均返回 2。
复测：badutf8 `exit:2`、`--baud -1` `exit:2`、`--baud 0`
`exit:2`；原 PASS/FAIL/dry-run 不变。另把 README 的
`--port` 示例补 `--baud 921600`，使示例与设备波特率一致
（`--baud` CLI 默认仍 115200，报告字段仍接受标准列表）。
Verdict. VERIFIED

## Round 64 — weather-station 子集串口校验脚本

分支 `lumin/lane-tools-r64`（从 `origin/main` `fa07115` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，命名数据形状后委托
`pstack:poteto-agent`（`qwen4-35b-a3b-ninfer` xhigh）实现，
父 chat 独立复跑全部 fixture；提交前走 deslop。本轮只新增
串口解析脚本，未烧录、未对板子做写操作。

### 225. 上游候选核查与 BME280 + ST7735 子集脚本

Evidence. `gh api repos/eMujakic/esp32-weather-station` 确认
license MIT、pushed_at 2026-12-29T23:36:12Z、顶层含
`main/`、`components/`（含 sensor_manager / display_driver /
telemetry_manager 等）、`sdkconfig.defaults`；README
`size: 0`（上游为空）。lane-tools 只做独立重写的串口解析
脚本，不复制上游代码。新增 `tools/weather-station-check.py`
（默认 dry-run；判定 `WEATHER-STATION` / `WEATHER` /
`BME280` / `ST7735` / `DISPLAY` 行：温度 -40..85 °C、湿度
0..100 %、气压 300..1100 hPa 三字段齐全，`Pa` 换算为
hPa，支持 `temp=`/`hum=`/`pres=` 与位置形式；同时要求
至少一条显示状态观测；缺压力 / 越界 / 缺显示状态
FAIL）。`python3 -m py_compile` 通过；dry-run `exit:0`；
合成日志 a/b PASS（exit 0）；c 缺压力、d 温度 200、e
缺显示状态、湿度 150、坏标签 `temp=abc` 均 FAIL（exit 1）；
缺失文件、无 `--port`/`--file`、非 UTF-8 文件 ERROR
（exit 2）。`tools/README.md` 已补索引行与小节。
Verdict. VERIFIED

### 226. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过。全部
100 个 Python 脚本 dry-run：99 个裸 `--dry-run` `exit:0`，
`serial-echo-check.py` 需 `--port`（既有设计）以
`--port /dev/ttyUSB0 --dry-run` 复核 `exit:0`。5 个 `.sh`
脚本同样需参数：`esp32-flash.sh` / `esp32-monitor.sh` /
`stm32-flash.sh`（`--elf build/firmware.elf`）/
`i2c-probe.sh --bus 0` / `wifi-scan.sh --iface wlo1`
均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 227. Round 64 实例的真实硬件验证

Evidence. 未运行：本机无 Round 64 目标硬件
（BME280 + ST7735 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实传感器采样与显示
未实测。
Verdict. INCONCLUSIVE

## Round 65 — MTCNN 级联核心串口校验脚本

分支 `lumin/lane-tools-r65`（从 `origin/main` `98505d6` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，命名数据形状
`(stage, width, height, count, boxes)` 后委托
`pstack:poteto-agent`（`qwen4-35b-a3b-ninfer` xhigh）实现，
父 chat 独立复跑全部 fixture；提交前走 deslop（去掉
`_parse_box` 的 `type: ignore`）。本轮只新增串口解析脚本，
未烧录、未对板子做写操作。

### 228. 上游候选核查与级联核心子集脚本

Evidence. `gh api repos/mauriciobarroso/mtcnn_esp32s3` 确认
license MIT、pushed_at 2023-04-19T18:57:49Z、顶层含
`main/`、`components/`、`models_weights/`。lane-tools 只做
独立重写的串口解析脚本，不复制上游代码。新增
`tools/mtcnn-core-check.py`（默认 dry-run；判定
`MTCNN-CORE` / `MTCNN` 行的级联阶段 p-net / r-net /
o-net（接受 pnet / rnet / onnet）、帧宽高须为正整数、
候选数整数且 >= 0、候选框 x,y,w,h 须在帧内且框数与
候选数一致，支持 `stage=`/`width=`/`height=`/`count=` 与
`box=`/`boxes=`（分号分隔）形式与位置形式
`MTCNN-CORE P-Net 320 240 2 10,20,50,40 100,80,60,60`）。
`python3 -m py_compile` 通过；dry-run `exit:0`；合成日志
labeled PASS、positional PASS、count 0 PASS、分号
`boxes=` PASS、多报告 PASS（exit 0）；负候选数、框越界
（300,20,50,40 于 320 宽帧）、未知阶段 `X-Net`、框数
与候选数不一致、多余元组、小数宽均 FAIL（exit 1）；
缺失文件、无 `--port`/`--file`、非 UTF-8 文件 ERROR
（exit 2）。`tools/README.md` 已补索引行与小节。
Verdict. VERIFIED

### 229. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过。全部
103 个 Python 脚本 dry-run：`fail=0`（`serial-echo-check.py`
需 `--port`（既有设计）以 `--port /dev/ttyUSB0 --dry-run`
复核仍 `exit:0`）。5 个 `.sh` 脚本同样需参数：
`esp32-flash.sh` / `esp32-monitor.sh` /
`stm32-flash.sh`（`--elf build/firmware.elf`）/
`i2c-probe.sh --bus 0` / `wifi-scan.sh --iface wlo1`
均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 230. Round 65 实例的真实硬件验证

Evidence. 未运行：本机无 Round 65 目标硬件
（MTCNN 级联核心的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实 P-Net 候选框与
回归阶段输出未实测。
Verdict. INCONCLUSIVE

## Round 66 — SML 帧串口校验脚本

分支 `lumin/lane-tools-r66`（从 `origin/main` `3b8e7cc` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，以现有 `examples/esp32s3/elv1-decode`
固件的帧语义（四 `0x1B` 起始/结束序列、长度字段、传输除数
`01 01`、起始字节 `0x76`、结束字节 `0x0A`、CRC-16/CCITT
多项式 `0x1021` 初值 `0x0000` 覆盖起始序列至 `0x0A`、六组
OBIS）命名数据形状 `(obis, kind)` 后直接实现，单文件无
fan-out，故无 subagent；父 chat 独立复跑全部 fixture；
提交前走 deslop。本轮只新增串口解析脚本，未烧录、未对
板子做写操作。

### 231. SML 帧校验脚本

Evidence. 新增 `tools/elv1-sml-check.py`（默认 dry-run；
判定 `SML` / `ELV1-SML` 行：报告形式要求帧起始/结束
状态与 CRC16 ok 及合法 OBIS（六组 `a-b:c.d.e*f` 每组
0..255，或 4..6 组点分形式），支持 `start=`/`end=`/
`crc=`/`obis=` 与裸状态词形式；十六进制帧转储形式
重算 CRC-16 并核对长度字段、传输除数、起始/结束
字节与双 `1B` 序列）。`python3 -m py_compile` 通过；
CRC 实现对已知向量 `123456789` 得 `0x31c3`（初值
`0x0000` 的 CRC-16/CCITT）；dry-run `exit:0`；合成
PASS（labeled、裸状态词、空格分隔 hex、连续 hex，
共 3 条）`exit:0`；坏 CRC（报告与 hex）、截断帧
（缺结束序列、缺结束状态）、坏长度、坏 OBIS
（缺 `*f`、组值 256、三组点分）均 FAIL（`exit:1`）；
缺失文件、非 UTF-8 文件、无 `--port`/`--file`、
`--baud -1` / `0`、不存在端口 ERROR（`exit:2`）。
`tools/README.md` 已补索引行与小节。
Verdict. VERIFIED

### 232. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过。全部
104 个 Python 脚本 dry-run：`fail=0`（`serial-echo-check.py`
需 `--port`（既有设计）以 `--port /dev/ttyUSB0 --dry-run`
复核仍 `exit:0`）。5 个 `.sh` 脚本同样需参数：
`esp32-flash.sh` / `esp32-monitor.sh` /
`stm32-flash.sh`（`--elf build/firmware.elf`）/
`i2c-probe.sh --bus 0` / `wifi-scan.sh --iface wlo1`
均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 233. Round 66 实例的真实硬件验证

Evidence. 未运行：本机无 Round 66 目标硬件
（`elv1-sml` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实电表串口帧解码
与 OBIS 输出未实测。
Verdict. INCONCLUSIVE

## Round 67 — Saturn NetLink 拨号 / 应答串口校验脚本

分支 `lumin/lane-tools-r67`（从 `origin/main` `aced7e3` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，以现有 `netlink-check.py` /
`ppp-dial-check.py` / `elv1-sml-check.py` 的报告语义命名
数据形状 `(dial, state, ppp)` 后直接实现，单文件无
fan-out，故无 subagent（`architect` / `interrogate` 同样
不适用）；父 chat 独立复跑全部 fixture；提交前走 deslop
（脚本内无多余注释，行为未改）。本轮只新增串口解析脚本，
未烧录、未对板子做写操作。

### 234. 上游候选核查与拨号 / 应答核心子集脚本

Evidence. `gh api repos/willll/ESP-SaturnModem-bridge` 确认
license MIT、pushed_at 2026-12-30T02:27:27Z、顶层含
`main/`、`tools/`、`docs/`、`test/`。lane-tools 只做
独立重写的串口解析脚本，不复制上游代码。新增
`tools/saturn-netlink-check.py`（默认 dry-run；判定
`SATURN-NETLINK` 行的拨号字符串（`ATDT` / `ATDP` 加号码
或裸号码，至少 3 位数字，仅数字与 `, - . ( ) * # ;`
分隔符）、拨号 / 应答状态（idle / dialing / answering /
connected / disconnected / error）与 PPP 协商阶段
（idle / negotiating / lcp / authentication / ipcp /
established / failed），支持 `dial=`（或 `dial_string=`）/
`state=`/`ppp=`（或 `stage=` / `negotiation=`）形式与
位置形式 `SATURN-NETLINK ATDT0912345678 dialing
negotiating`；PASS 要求至少一条合法报告且至少一条
connected + established）。`python3 -m py_compile` 通过；
dry-run `exit:0`（无参数 / `--file` / `--port` 均然）；
合成日志 labeled PASS、拨号序列 PASS、位置形式
`ATDT123,4567 connected established` PASS、裸号码
`stage=` PASS、`dial_string=` / `negotiation=` 别名 PASS
（exit 0）；坏拨号字符串（`ATDTabc`）、空 `ATDT`、两位
号码、错误状态 `ringing`、未知 PPP 阶段 `weird`、
connected 但仍 negotiating、缺 `ppp` 字段、无 token、
空文件均 FAIL（exit 1）；缺失文件、非 UTF-8 文件、无
`--port`/`--file`、`--baud -1`、不存在端口 ERROR
（exit 2）。`tools/README.md` 已补索引行与小节。
Verdict. VERIFIED

### 235. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过。全部
105 个 Python 脚本 dry-run：裸 `--dry-run` 仅
`serial-echo-check.py` 失败（既有设计需 `--port`），以
`--port /dev/ttyUSB0 --dry-run` 复核 `exit:0`，有效
`fail=0`。5 个 `.sh` 脚本同样需参数：
`esp32-flash.sh` / `esp32-monitor.sh`（`--port
/dev/ttyUSB0`）/ `stm32-flash.sh`（`--elf
build/firmware.elf`）/ `i2c-probe.sh --bus 0` /
`wifi-scan.sh --iface wlo1` 均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 236. Round 67 实例的真实硬件验证

Evidence. 未运行：本机无 Round 67 目标硬件
（`saturn-netlink` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实拨号 / 应答状态机
与 PPP 协商输出未实测。
Verdict. INCONCLUSIVE

## Round 68 — SML TLV 记录遍历串口校验脚本

分支 `lumin/lane-tools-r68`（从 `origin/main` `af86c09` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，以现有 `examples/esp32s3/elv1-sml`
固件的 TLV 语义（头字节高 2 位为类型 octet/int/bool/list、
低 6 位为长度，`0x3F` 转入扩展长度、续位 `0x40`、list 按
元素计数）命名数据形状 `(obis, kind, type, length)` 后直接
实现，单文件无 fan-out，故无 subagent；父 chat 独立复跑全部
fixture；提交前走 deslop（脚本内无多余注释，行为未改）。
本轮只新增串口解析脚本，未烧录、未对板子做写操作。

### 237. TLV 遍历校验脚本

Evidence. 本轮无外部上游候选：brief 给定的是 ELV1 队列的
TLV 遍历子集，语义取自仓库内 `elv1-sml/main/sml.c` 的
`tlv_read_header` / `tlv_skip` 实现，独立重写，不复制任何
外部代码。新增 `tools/elv1-tlv-check.py`（默认 dry-run；
判定 `ELV1-TLV` / `TLV` 行：报告形式要求记录类型
（octet / int / bool / list）、长度（int 1..8、bool 恰为 1、
list >= 1）与合法 OBIS（六组 `a-b:c.d.e*f` 每组 0..255，
或 4..6 组点分形式），支持 `type=`/`length=`（或 `len=`）/
`obis=` 与可选 `header=`（高 2 位须与类型一致，低 6 位须
等于长度或为 `0x3F` 扩展编码）/`value=`；十六进制转储形
式（空格分隔或连续）重跑 TLV 遍历：`0x3F` 扩展长度按
续位累加低 6 位，list 按元素计数递归遍历子记录，须包含
一条长度为 6 的 octet 记录作为 OBIS）。`python3 -m
py_compile` 通过；dry-run `exit:0`（无参数 / `--port` 均然）；
合成 PASS（labeled 4 条含 header 校验、空格分隔 hex、
嵌套 list hex、扩展长度 `3f` hex、连续 hex，共 8 条）
`exit:0`；坏类型（`string`）、截断长度（扩展长度缺续字节
`3f 46`、载荷不足 `42 01`、list 子记录截断）、int 长度 0、
头字节与类型/长度不符、坏 OBIS（`*256`）、无 OBIS 的 hex
（`42 12 34`）、缺字段、空文件均 FAIL（exit 1）；缺失文件、
非 UTF-8 文件、无 `--port`/`--file`、`--baud -1` / `0`、
不存在端口 ERROR（exit 2）。`tools/README.md` 已补索引行
与小节。
Verdict. VERIFIED

### 238. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过。全部
106 个 Python 脚本 dry-run：`fail=0`（`serial-echo-check.py`
需 `--port`（既有设计）以 `--port /dev/ttyUSB0 --dry-run`
复核仍 `exit:0`）。5 个 `.sh` 脚本同样需参数：
`esp32-flash.sh` / `esp32-monitor.sh`（`--port
/dev/ttyUSB0`）/ `stm32-flash.sh`（`--elf
build/firmware.elf`）/ `i2c-probe.sh --bus 0` /
`wifi-scan.sh --iface wlo1` 均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 239. Round 68 实例的真实硬件验证

Evidence. 未运行：本机无 Round 68 目标硬件
（`elv1-tlv` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实电表 TLV 记录遍历
与 OBIS 输出未实测。
Verdict. INCONCLUSIVE

## Round 69 — OBIS 寄存器串口校验脚本

分支 `lumin/lane-tools-r69`（从 `origin/main` `7963880`
切出）。本轮按 poteto-mode Feature playbook 执行：先 Read
SKILL.md 与 `playbooks/feature.md`，以现有
`elv1-sml-check.py` / `elv1-tlv-check.py` 的报告语义命名
数据形状 `(canonical_obis, name, unit, value)` 与注册表
`_REGISTERS`（每个寄存器一条 `(OBIS, 名称别名, 单位, 下限,
上限, 点分别名)`）后直接实现，单文件无 fan-out，故无
subagent；父 chat 独立复跑全部 fixture；提交前走 deslop
（脚本内无多余注释，行为未改）。本轮只新增串口解析脚本，
未烧录、未对板子做写操作。

### 240. OBIS 寄存器校验脚本

Evidence. 本轮无外部上游候选：brief 未给上游仓库，仓库内
尚无 `examples/esp32s3/elv1-obis` 实例（`origin/main`
`7963880` 仅有 `elv1-decode` / `elv1-sml` / `elv1-tlv`），
寄存器表取自仓库内既有 OBIS 惯例（`1-0:1.8.0*255` 等
六组码）与标准 OBIS 功率 / 能量 / 电压 / 电流码位，独立
重写，不复制任何外部代码。新增 `tools/elv1-obis-check.py`
（默认 dry-run；判定 `ELV1-OBIS` / `OBIS` 行的
`obis=`（或 `code=`）/ `name=`（或 `register=` / `reg=`）/
`unit=` / `value=` 四字段：OBIS 须命中已知寄存器表
（功率 `1-0:1.7.0*255` / `1-0:2.7.0*255`、能量
`1-0:1.8.0*255` / `1-0:2.8.0*255`、电压 `32/52/72.7.0`、
电流 `31/51/71.7.0`，接受规范 SML 形式、去掉 `*255` 的
形式与三组点分形式），名称须为该寄存器别名之一，单位须
精确等于 Wh / W / V / A，值须为有限数且在范围内
（能量 0..9999999999 Wh、功率 0..100000 W、电压 0..300 V、
电流 0..200 A）；任一候选行未知寄存器、坏单位、名称不符、
缺字段、非数值或越界即整轮 FAIL，PASS 要求至少一条合法
报告且无无效候选行）。`python3 -m py_compile` 通过；
dry-run `exit:0`（无参数 / `--file` / `--port` 均然）；
合成 PASS（12 条，含点分别名、无 `*255` 形式、
`code=` / `register=` 别名、上界能量值）`exit:0`；未知
寄存器（`1-0:99.7.0*255`）、坏单位（`Wh` 充当功率、
小写 `w`）、越界（功率 100001、电压 -1）、名称不符、
非数值 `abc`、缺 `unit`、一条合法 + 一条未知寄存器
混合、无 token、空文件均 FAIL（exit 1）；缺失文件、非
UTF-8 文件、无 `--port`/`--file`、`--baud -1` / `0`、
不存在端口、未知参数 ERROR（exit 2）。脚本 8150 字节。
`tools/README.md` 已补索引行与小节。
Verdict. VERIFIED

### 241. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过。全部
107 个 Python 脚本 dry-run：裸 `--dry-run` 仅
`serial-echo-check.py` 失败（既有设计需 `--port`），以
`--port /dev/ttyUSB0 --dry-run` 复核 `exit:0`，有效
`fail=0`。5 个 `.sh` 脚本同样需参数：
`esp32-flash.sh` / `esp32-monitor.sh`（`--port
/dev/ttyUSB0`）/ `stm32-flash.sh`（`--elf
build/firmware.elf`）/ `i2c-probe.sh --bus 0` /
`wifi-scan.sh --iface wlo1` 均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 242. Round 69 实例的真实硬件验证

Evidence. 未运行：本机无 Round 69 目标硬件
（`elv1-obis` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实 OBIS 寄存器提取
与周期串口报告未实测。
Verdict. INCONCLUSIVE

## Round 70 — CRC16-CCITT 串口校验脚本

分支 `lumin/lane-tools-r70`（从 `origin/main` `8666f8f`
切出）。本轮按 poteto-mode Feature playbook 执行：先 Read
SKILL.md 与 `playbooks/feature.md`，以仓库内 `elv1-sml`
的 CRC 定义（多项式 `0x1021`、初值 `0x0000`、非反射、无
最终异或、尾部小端）命名数据形状
`("report"|"hex", length, computed, expected)` 与
`("summary", ok, fail)` 后直接实现，单文件无 fan-out，
故无 subagent（父 chat 独立复跑全部 fixture）；提交前走
deslop（脚本内无多余注释，行为未改）。本轮只新增串口
解析脚本，未烧录、未对板子做写操作。

### 243. CRC16-CCITT 校验脚本

Evidence. 本轮无外部上游候选：brief 未给上游仓库，
`origin/main` `8666f8f` 尚无 `examples/esp32s3/elv1-crc`
实例，CRC 参数取自仓库内 `elv1-sml`（`sml.c` /
README）既有定义，独立重写，不复制任何外部代码。新增
`tools/elv1-crc-check.py`（默认 dry-run；判定
`ELV1-CRC` / `CRC` 行三种形式：标注报告
`length=`（或 `len=`）/ `computed=`（或 `calc=`）/
`expected=`（或 `received=`）/ `result=`（或 `status=`），
计算值与期望值须在 `0..0xFFFF` 且一致性与 ok/fail 结果
相符；计数摘要 `ok=` / `fail=`（非负整数）；十六进制
转储（空格分隔或连续字节，含 `data=` 前缀形式），对除
尾部两字节外重算 CRC16-CCITT 并与尾部小端 CRC 比较，
帧长须 `>= 3`）。长度 0、CRC 不匹配、结果不一致、坏
十六进制、缺字段、坏计数均使整轮 FAIL，PASS 要求至少
一条合法报告且无无效候选行。`python3 -m py_compile`
通过；dry-run（无参数 / `--file` / `--port`）均 `exit:0`；
合成 PASS（5 条：标注报告含十进制期望值、别名形式
`calc=` / `trailing=` / `status=`，`data=` 转储、混合
连续 + 字节转储、`ok=4 fail=0` 摘要）`exit:0`（校验值
`123456789` -> `0x31C3`，与初值 `0x0000` 的 CRC16-CCITT
一致）；CRC 不匹配、长度 0、坏十六进制（`GG`）、转储
CRC 不匹配、结果不一致（`result=fail` 但 CRC 相等）、
缺 `expected`、`data=` 空转储、帧长 2、负 `ok` 计数、
空文件均 FAIL（exit 1）；缺失文件、非 UTF-8 文件、无
`--port`/`--file`、`--baud 0`、不存在端口、未知参数
ERROR（exit 2）。脚本 11137 字节。`tools/README.md`
已补索引行与小节。
Verdict. VERIFIED

### 244. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过。全部
108 个 Python 脚本 dry-run：裸 `--dry-run` 仅
`serial-echo-check.py` 失败（既有设计需 `--port`，与
`origin/main` 无差异），以 `--port /dev/ttyUSB0 --dry-run`
复核 `exit:0`，有效 `fail=0`。5 个 `.sh` 脚本同样需参数：
`esp32-flash.sh` / `esp32-monitor.sh`（`--port
/dev/ttyUSB0`）/ `stm32-flash.sh`（`--elf
build/firmware.elf`）/ `i2c-probe.sh --bus 0` /
`wifi-scan.sh --iface wlo1` 均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 245. Round 70 实例的真实硬件验证

Evidence. 未运行：本机无 Round 70 目标硬件
（`elv1-crc` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实串口帧的 CRC
计算、ok/fail 计数与周期报告未实测。
Verdict. INCONCLUSIVE

## Round 71 — SML 帧边界串口校验脚本

分支 `lumin/lane-tools-r71`（从 `origin/main` `2d5f91a`
切出）。本轮按 poteto-mode Feature playbook 执行：先 Read
SKILL.md 与 `playbooks/feature.md`，命名数据形状
`("report", length)` 与 `("hex", frame_length,
payload_length)`（hex 帧长含两端 5 字节标记，载荷长为
标记之间的字节数）后直接实现。Throughput checkpoint：
Blocking first steps 为读 playbook 与既有
`elv1-crc-check.py` / `elv1-sml-check.py` 并确认
`origin/main` 尚无 `elv1-frame` 实例；Independent
workstreams 为 n/a（单文件脚本 + README + 决策记录串行）；
Shared mutable state 为 n/a（只改独占路径，无共享写入）；
Smallest safe decomposition 为单 owner 直接实现，单文件
无 fan-out，故无 subagent（父 chat 独立复跑全部
fixture）；提交前走 deslop（脚本内无多余注释，行为未改）。
本轮只新增串口解析脚本，未烧录、未对板子做写操作。

### 246. 帧边界校验脚本

Evidence. 本轮无外部上游候选：brief 未给上游仓库，
`origin/main` `2d5f91a` 尚无 `examples/esp32s3/elv1-frame`
实例，标记定义取自 brief（起始 `1B 1B 1B 1B 01`、
结束 `1B 1B 1B 1B 1A`）与仓库内 `elv1-sml` 的
`1B` 起始序列惯例，独立重写，不复制任何外部代码。新增
`tools/elv1-frame-check.py`（默认 dry-run；判定
`ELV1-FRAME` / `FRAME` 行两种形式：标注报告要求起始
标记（`start=` / `start_marker=` / `frame_start=`）、
结束标记（`end=` / `end_marker=` / `frame_end=`）与帧长
（`length=` / `len=` / `frame_length=` / `size=`），或裸
状态词形式（`start ok end ok length 42`）；标记值可用
ok/pass/valid/true/yes/found/present，或完整十六进制
序列（忽略 `0x`、`:`, `-`、`_` 分隔符），可选
`result=` 须为 ok 类；十六进制转储形式（空格分隔或
连续字节，可带 `data=` 前缀）定位第一个起始标记与其后
第一个结束标记，帧长为两标记间含标记的字节数，且两
标记之间至少有一字节）。缺起始标记、缺结束标记、标记
不符、帧长 0、坏长度、坏十六进制或缺字段均使整轮
FAIL，PASS 要求至少一条合法报告且无无效候选行。
`python3 -m py_compile` 通过；dry-run（无参数 /
`--file` / `--port`）均 `exit:0`；合成 PASS（7 条：标注
ok 词、十六进制标记与 `len=0x2A`、别名形式、裸状态词、
空格分隔 hex、连续 `data=` hex、含前导字节的 hex，
报告 lengths 11/13/17/25/42）`exit:0`；缺起始标记、
缺结束标记、帧长 0、坏起始标记 `...02`、坏结束标记
`...1B`、hex 缺起始 / 缺结束 / 标记相邻（长度 0）、坏
十六进制 `ZZ`、长度 `abc`、长度 `-1`、`result=fail`、
一条合法 + 一条帧长 0 混合、空文件、无 token 均 FAIL
（exit 1）；缺失文件、非 UTF-8 文件、无
`--port`/`--file`、`--baud 0`、不存在端口、未知参数
ERROR（exit 2）。脚本 10801 字节。`tools/README.md`
已补索引行与小节。
Verdict. VERIFIED

### 247. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过。全部
109 个 Python 脚本 dry-run：裸 `--dry-run` 仅
`serial-echo-check.py` 失败（既有设计需 `--port`，与
`origin/main` 无差异），以 `--port /dev/ttyUSB0 --dry-run`
复核 `exit:0`，有效 `fail=0`。5 个 `.sh` 脚本同样需参数：
`esp32-flash.sh` / `esp32-monitor.sh`（`--port
/dev/ttyUSB0`）/ `stm32-flash.sh`（`--elf
build/firmware.elf`）/ `i2c-probe.sh --bus 0` /
`wifi-scan.sh --iface wlo1` 均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 248. Round 71 实例的真实硬件验证

Evidence. 未运行：本机无 Round 71 目标硬件
（`elv1-frame` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实串口帧边界检测、
帧长报告与周期报告未实测。
Verdict. INCONCLUSIVE

## Round 72 — SML telegram 速率限制串口校验脚本

分支 `lumin/lane-tools-r72`（从 `origin/main` `44620f5`
切出）。本轮按 poteto-mode Feature playbook 执行：先 Read
SKILL.md 与 `playbooks/feature.md`，命名数据形状
`("report", window, count, rate, dropped)`（window 为浮点
秒、count / dropped 为整数、rate 为每秒 telegram 数，
须与 `count / window` 一致）后直接实现。Throughput
checkpoint：Blocking first steps 为读 playbook 与既有
`elv1-frame-check.py` / `elv1-crc-check.py` 并确认
`origin/main` 尚无 `elv1-rate` 实例；Independent
workstreams 为 n/a（单文件脚本 + README + 决策记录串行）；
Shared mutable state 为 n/a（只改独占路径，无共享写入）；
Smallest safe decomposition 为单 owner 直接实现，单文件
无 fan-out，故无 subagent（父 chat 独立复跑全部
fixture）；提交前走 deslop（脚本内无多余注释，行为未改）。
本轮只新增串口解析脚本，未烧录、未对板子做写操作。

### 249. 速率限制校验脚本

Evidence. 本轮无外部上游候选：brief 未给上游仓库，
`origin/main` `44620f5` 尚无 `examples/esp32s3/elv1-rate`
实例，字段定义取自 brief（窗口秒数、telegram 数、速率、
丢弃数），独立重写，不复制任何外部代码。新增
`tools/elv1-rate-check.py`（默认 dry-run；判定
`ELV1-RATE` / `RATE` 行：标注报告要求窗口
（`window=` / `window_s=` / `window_sec=` /
`window_seconds=`）、计数（`count=` / `telegram_count=` /
`telegrams=` / `total=`）、速率（`rate=` / `rate_per_s=` /
`telegrams_per_s=` / `tps=`）与丢弃数
（`dropped=` / `drops=` / `dropped_count=`），或裸字段
形式（`window 10 count 42 rate 4.2 dropped 3`）；窗口须
大于 0，计数与丢弃数须为非负整数，速率须非负且与
`count / window` 一致（容差相对 1% / 绝对 0.01））。
窗口为 0、计数为负、速率越界、丢弃数为负、坏数值或缺
字段均使整轮 FAIL，PASS 要求至少一条合法报告且无无效
候选行。`python3 -m py_compile` 通过；dry-run（无参数 /
`--file` / `--port`）均 `exit:0`；合成 PASS（5 条：标注
形式、别名形式、裸字段形式、窗口 `2s` 与计数 0、速率
`2.0/s`，报告 windows 10.0/5.0/3.0/2.0/4.0、counts
42/7/10/0/8、rates 4.2/1.4/3.33/0.0/2.0、dropped
3/0/1/0/2）`exit:0`；窗口 0、计数 -1、速率 9.9 与
`count / window` 不符、速率 -1、丢弃数 -2、缺字段、
窗口 `abc`、计数 `4.5`、一条合法 + 一条窗口 0 混合、
空文件、无 token 均 FAIL（exit 1）；缺失文件、非 UTF-8
文件、无 `--port`/`--file`、`--baud 0`、`--duration 0`、
不存在端口、未知参数 ERROR（exit 2）。脚本 8470 字节。
`tools/README.md` 已补索引行与小节。
Verdict. VERIFIED

### 250. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过。全部
110 个 Python 脚本 dry-run：裸 `--dry-run` 仅
`serial-echo-check.py` 失败（既有设计需 `--port`，与
`origin/main` 无差异），以 `--port /dev/ttyUSB0 --dry-run`
复核 `exit:0`，有效 `fail=0`。5 个 `.sh` 脚本同样需参数：
`esp32-flash.sh` / `esp32-monitor.sh`（`--port
/dev/ttyUSB0`）/ `stm32-flash.sh`（`--elf
build/firmware.elf`）/ `i2c-probe.sh --bus 0` /
`wifi-scan.sh --iface wlo1` 均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 251. Round 72 实例的真实硬件验证

Evidence. 未运行：本机无 Round 72 目标硬件
（`elv1-rate` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实串口速率报告、
滑动窗口计数与丢弃计数未实测。
Verdict. INCONCLUSIVE

## Round 73 — SML telegram 事件日志串口校验脚本

分支 `lumin/lane-tools-r73`（从 `origin/main` `88bcf5e`
切出）。本轮按 poteto-mode Feature playbook 执行：先 Read
SKILL.md 与 `playbooks/feature.md`，命名数据形状
`("entry", timestamp, obis, count)`（timestamp 为有限
数值且大于等于 0、obis 为 SML 六组码或 3..6 组点分码、
count 为 0..100000 的整数）后直接实现。Throughput
checkpoint：Blocking first steps 为读 playbook 与既有
`elv1-rate-check.py` / `elv1-obis-check.py` /
`elv1-sml-check.py` 并确认 `origin/main` 尚无
`elv1-log-check.py` 与 `examples/esp32s3/elv1-log`；
Independent workstreams 为 n/a（单文件脚本 + README +
决策记录串行）；Shared mutable state 为 n/a（只改独占
路径，无共享写入）；Smallest safe decomposition 为单
owner 直接实现，单文件无 fan-out，故无 subagent（父
chat 独立复跑全部 fixture）；提交前走 deslop（脚本内
无多余注释，行为未改）。本轮只新增串口解析脚本，未
烧录、未对板子做写操作。

### 252. 事件日志校验脚本

Evidence. 本轮无外部上游候选：brief 未给上游仓库，
`origin/main` `88bcf5e` 尚无 `examples/esp32s3/elv1-log`
实例，字段定义取自 brief（时间戳、OBIS、计数），独立
重写，不复制任何外部代码。新增
`tools/elv1-log-check.py`（默认 dry-run；判定
`ELV1-LOG` / `LOG` 行：标注报告要求时间戳
（`timestamp=` / `ts=` / `time=` / `uptime=` /
`elapsed=`）、OBIS（`obis=` / `code=`）与计数
（`count=` / `entries=` / `total=` / `n=` /
`event_count=`），或裸字段形式（`timestamp 12345
obis 1.8.0 count 3`）；时间戳须为有限数值且大于等于
0，OBIS 须为 SML 六组形式 `a-b:c.d.e*f`（各组
0..255）或 3..6 组点分形式（可带 `(unit)` 后缀），
计数须为 0..100000 的整数）。负时间戳、坏 OBIS
（`1.8` 两组、`999.8.0` 超组范围）、计数越界
（-1 / 100001 / `4.5`）、坏数值或缺字段均使整轮
FAIL，PASS 要求至少一条合法报告且无无效候选行。
`python3 -m py_compile` 通过；dry-run（无参数 /
`--file` / `--port`）均 `exit:0`；合成 PASS（4 条：
标注形式、别名 `ts=`/`code=`/`entries=` 与 SML
六组码、裸字段形式与 `(kW)` 后缀、时间戳 `0` 与
计数 `0`、时间戳 `999ms` 与别名 `time=`/`total=`，
报告 timestamps 12345.0/12.5/0.0/999.0、counts
3/100000/0/42）`exit:0`；负时间戳 -1、坏 OBIS
`1.8` / `999.8.0`、计数 100001 / -1 / `4.5`、缺
字段、时间戳 `abc`、一条合法 + 一条负时间戳混合、
空文件、无 token 均 FAIL（exit 1）；缺失文件、非
UTF-8 文件、无 `--port`/`--file`、`--baud 0`、
`--duration 0`、不存在端口、未知参数 ERROR
（exit 2）。脚本 8170 字节。`tools/README.md`
已补索引行与小节。
Verdict. VERIFIED

### 253. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过。
全部 111 个 Python 脚本 dry-run：`serial-echo-check.py`
以 `--port /dev/ttyUSB0 --dry-run` 复核 `exit:0`，
其余裸 `--dry-run` 均 `exit:0`，有效 `fail=0`。5 个
`.sh` 脚本同样需参数：`esp32-flash.sh` /
`esp32-monitor.sh`（`--port /dev/ttyUSB0`）/
`stm32-flash.sh`（`--elf build/firmware.elf`）/
`i2c-probe.sh --bus 0` / `wifi-scan.sh --iface wlo1`
均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 254. Round 73 实例的真实硬件验证

Evidence. 未运行：本机无 Round 73 目标硬件
（`elv1-log` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实串口事件日志报
告、环形缓冲计数与最新条目未实测。
Verdict. INCONCLUSIVE

## Round 74 — SML telegram 统计聚合串口校验脚本

分支 `lumin/lane-tools-r74`（从 `origin/main` `cfbcc98`
切出）。本轮按 poteto-mode Feature playbook 执行：先 Read
SKILL.md 与 `playbooks/feature.md`，命名数据形状
`("report", window, count, min, max, sum, obis)`（window
为大于 0 的有限数值、count 为非负整数、min / max / sum
为有限数值且 min 不大于 max、sum 落在
`[count * min, count * max]` 内（count 为 0 时 sum 须为
0）、obis 可选且须为 SML 六组码或 3..6 组点分码）后直接
实现。Throughput checkpoint：Blocking first steps 为读
playbook 与既有 `elv1-rate-check.py` / `elv1-log-check.py`
并确认 `origin/main` 尚无 `elv1-stats-check.py` 与
`examples/esp32s3/elv1-stats`；Independent workstreams 为
n/a（单文件脚本 + README + 决策记录串行）；Shared mutable
state 为 n/a（只改独占路径，无共享写入）；Smallest safe
decomposition 为单 owner 直接实现，单文件无 fan-out，故无
subagent（父 chat 独立复跑全部 fixture）；提交前走 deslop
（脚本内无多余注释，行为未改）。本轮只新增串口解析脚本，
未烧录、未对板子做写操作。

### 255. 统计聚合校验脚本

Evidence. 本轮无外部上游候选：brief 未给上游仓库，
`origin/main` `cfbcc98` 尚无 `examples/esp32s3/elv1-stats`
实例，字段定义取自 brief（窗口、计数、min/max/sum），
独立重写，不复制任何外部代码。新增
`tools/elv1-stats-check.py`（默认 dry-run；判定
`ELV1-STATS` / `STATS` 行：标注报告要求窗口
（`window=` / `window_s=` / `window_sec=` /
`window_seconds=`）、计数（`count=` / `telegram_count=` /
`telegrams=` / `total=` / `n=`）、min（`min=` /
`minimum=` / `min_value=`）、max（`max=` / `maximum=` /
`max_value=`）与 sum（`sum=` / `total_sum=` /
`sum_value=`），可选 OBIS（`obis=` / `code=`），或裸
字段形式（`window 60 count 3 min 100 max 300 sum 600`）；
window 须为有限数值且大于 0，count 须为非负整数，
min / max / sum 须为有限数值且 min 不大于 max，sum 须
落在 `[count * min, count * max]` 内（容差为相对 1e-6，
count 为 0 时 sum 须为 0），OBIS 须为 SML 六组形式
`a-b:c.d.e*f`（各组 0..255）或 3..6 组点分形式）。
负计数、min 大于 max、sum 越界（高于 `count*max`、
低于 `count*min`、count 为 0 时 sum 非 0）、window
为 0、坏 OBIS（`999.8.0`）、坏数值或缺字段均使整轮
FAIL，PASS 要求至少一条合法报告且无无效候选行。
`python3 -m py_compile` 通过；dry-run（无参数 /
`--file` / `--port`）均 `exit:0`；合成 PASS（4 条：
标注形式含 OBIS `1.8.0`、别名 `window_s=`/`telegram_count=`/
`minimum=` 与 SML 六组码 `1-0:1.8.0*255`、裸字段形式
count=1 且 min=max=sum=42、count=0 且 sum=0，报告
windows 60.0/30.0/60.0/10.0、counts 3/2/1/0、sums
600.0/31.0/42.0/0.0）`exit:0`；负计数 -1、min 300 >
max 100、sum 999 高于 `[200, 400]`、sum 50 低于
`[200, 400]`、count 0 且 sum 5、window 0、缺字段
（sum）、计数 `abc`、坏 OBIS `999.8.0`、一条合法 +
一条负计数混合、空文件均 FAIL（exit 1）；缺失文件、
非 UTF-8 文件、无 `--port`/`--file`、`--baud 0`、
`--duration 0`、不存在端口、未知参数 ERROR（exit 2）。
脚本 9962 字节。`tools/README.md` 已补索引行与小节。
Verdict. VERIFIED

### 256. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过
（输出 `PY-COMPILE-ALL-OK`）。全部 112 个 Python 脚本
dry-run：`serial-echo-check.py` 以
`--port /dev/ttyUSB0 --dry-run` 复核 `exit:0`，其余裸
`--dry-run` 均 `exit:0`，汇总 `python total=112 fail=0`。
5 个 `.sh` 脚本同样需参数：`esp32-flash.sh` /
`esp32-monitor.sh`（`--port /dev/ttyUSB0`）/
`stm32-flash.sh`（`--elf build/firmware.elf`）/
`i2c-probe.sh --bus 0` / `wifi-scan.sh --iface wlo1`
均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 257. Round 74 实例的真实硬件验证

Evidence. 未运行：本机无 Round 74 目标硬件
（`elv1-stats` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实串口统计聚合报
告、窗口内计数与 OBIS 值 min/max/sum 未实测。
Verdict. INCONCLUSIVE

## Round 75 — SML telegram 滚动平均串口校验脚本

分支 `lumin/lane-tools-r75`（从 `origin/main` `011bd52`
切出）。本轮按 poteto-mode Feature playbook 执行：先 Read
SKILL.md 与 `playbooks/feature.md`，命名数据形状
`("report", window, count, mean, min, max, sum, obis)`
（window 为大于 0 的有限数值、count 为非负整数、mean
为有限数值且 count 为 0 时须为 0、可选 min / max 有限
且 min 不大于 max 且 mean 落在 `[min, max]` 内、可选
sum 须满足 `mean == sum / count`（count 为 0 时 sum 须
为 0）、obis 可选且须为 SML 六组码或 3..6 组点分码）
后直接实现。Throughput checkpoint：Blocking first steps
为读 playbook 与既有 `elv1-stats-check.py` /
`elv1-rate-check.py` 并确认 `origin/main` 尚无
`elv1-avg-check.py` 与 `examples/esp32s3/elv1-avg`；
Independent workstreams 为 n/a（单文件脚本 + README +
决策记录串行）；Shared mutable state 为 n/a（只改独占
路径，无共享写入）；Smallest safe decomposition 为单
owner 直接实现，单文件无 fan-out，故无 subagent（父
chat 独立复跑全部 fixture）；提交前走 deslop（脚本仅
模块 docstring，无多余注释，行为未改）。本轮只新增串
口解析脚本，未烧录、未对板子做写操作。

### 258. 滚动平均校验脚本

Evidence. 本轮无外部上游候选：brief 未给上游仓库，
`origin/main` `011bd52` 尚无 `examples/esp32s3/elv1-avg`
实例，字段定义取自 brief（窗口、样本计数、均值），独
立重写，不复制任何外部代码。新增
`tools/elv1-avg-check.py`（默认 dry-run；判定
`ELV1-AVG` / `AVG` 行：标注报告要求窗口
（`window=` / `window_s=` / `window_sec=` /
`window_seconds=`）、样本计数（`count=` /
`sample_count=` / `samples=` / `telegrams=` / `total=`）
与均值（`mean=` / `avg=` / `average=`），可选
min（`min=` / `minimum=` / `min_value=`）、max
（`max=` / `maximum=` / `max_value=`）、sum
（`sum=` / `total_sum=` / `sum_value=`）与 OBIS
（`obis=` / `code=`），或裸字段形式（`window 60 count
3 mean 200`）；window 须为有限数值且大于 0，count 须
为非负整数，mean 须为有限数值且 count 为 0 时须为 0，
min 不大于 max 且 mean 落在 `[min, max]` 内（容差为
相对 1e-6），sum 须满足 `mean == sum / count`（count
为 0 时 sum 须为 0），OBIS 须为 SML 六组形式
`a-b:c.d.e*f`（各组 0..255）或 3..6 组点分形式）。
窗口为 0、负计数、均值越界（低于 min、高于 max、与
`sum / count` 不一致、count 为 0 时 mean 非 0）、min
大于 max、坏 OBIS（`999.8.0`）、坏数值或缺字段均使
整轮 FAIL，PASS 要求至少一条合法报告且无无效候选行。
`python3 -m py_compile` 通过；dry-run（无参数 /
`--file` / `--port`）均 `exit:0`；合成 PASS（4 条：
标注形式含 min/max/sum 与 OBIS `1.8.0`、别名
`window_s=`/`sample_count=`/`avg=` 与 SML 六组码
`1-0:1.8.0*255`、裸字段形式 count=1、count=0 且
mean=0 且 sum=0，报告 windows 60.0/30.0/60.0/10.0、
counts 3/2/1/0、means 200.0/15.5/42.0/0.0）`exit:0`；
窗口 0、负计数 -1、均值 400 高于 max 300、均值 50
低于 min 100、均值 200 与 sum 999 / count 3 不一致、
count 0 且 mean 5、min 300 > max 100、缺字段（mean）、
均值 `abc`、坏 OBIS `999.8.0`、一条合法 + 一条窗口
0 混合、空文件、无 token 均 FAIL（exit 1）；缺失文件、
非 UTF-8 文件、无 `--port`/`--file`、`--baud 0`、
`--duration 0`、不存在端口、未知参数 ERROR（exit 2）。
脚本 10936 字节。`tools/README.md` 已补索引行与小节。
Verdict. VERIFIED

### 259. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过
（输出 `PY-COMPILE-ALL-OK`）。全部 113 个 Python 脚本
dry-run：`serial-echo-check.py` 以
`--port /dev/ttyUSB0 --dry-run` 复核 `exit:0`，其余裸
`--dry-run` 均 `exit:0`，汇总 `python total=113 fail=0`。
5 个 `.sh` 脚本同样需参数：`esp32-flash.sh` /
`esp32-monitor.sh`（`--port /dev/ttyUSB0`）/
`stm32-flash.sh`（`--elf build/firmware.elf`）/
`i2c-probe.sh --bus 0` / `wifi-scan.sh --iface wlo1`
均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 260. Round 75 实例的真实硬件验证

Evidence. 未运行：本机无 Round 75 目标硬件
（`elv1-avg` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实串口滚动平均报
告、滑动窗口内样本计数与 OBIS 值均值未实测。
Verdict. INCONCLUSIVE

## Round 76 — SML telegram 峰值串口校验脚本

分支 `lumin/lane-tools-r76`（从 `origin/main` `7ec207f` 切出）。
本轮按 poteto-mode Feature playbook 执行：先 Read SKILL.md 与
`playbooks/feature.md`，命名数据形状 `("peak", peak, timestamp,
obis)`（peak 为有限数值且不小于 0、timestamp 为有限数值且落在
`[0, 9223372036854775807]`、obis 为 SML 六组码或 3..6 组点分码）
后直接实现。Throughput checkpoint：Blocking first steps 为读
playbook 与既有 `elv1-avg-check.py` / `elv1-log-check.py` /
`elv1-stats-check.py` 并确认 `origin/main` 尚无
`elv1-peak-check.py` 与 `examples/esp32s3/elv1-peak`；Independent
workstreams 为 n/a（单文件脚本 + README + 决策记录串行）；Shared
mutable state 为 n/a（只改独占路径，无共享写入）；Smallest safe
decomposition 为单 owner 直接实现，单文件无 fan-out，故无
subagent（父 chat 独立复跑全部 fixture）；提交前走 deslop（脚本
仅模块 docstring，无多余注释，行为未改）。本轮只新增串口解析
脚本，未烧录、未对板子做写操作。

### 261. 峰值校验脚本

Evidence. 本轮无外部上游候选：brief 未给上游仓库，`gh api
repos/lumincc/ESP32-STM32-Projects` 返回 license `MIT`、
pushed_at `2026-12-30T06:20:52Z`，`origin/main` `7ec207f` 尚无
`examples/esp32s3/elv1-peak` 实例，字段定义取自 brief（峰值、
时间戳、OBIS），独立重写，不复制任何外部代码。新增
`tools/elv1-peak-check.py`（默认 dry-run；判定 `ELV1-PEAK` /
`PEAK` 行：标注报告要求峰值（`peak=` / `peak_value=` /
`value=`）、峰值发生时间戳（`timestamp=` / `ts=` / `time=` /
`uptime=` / `elapsed=` / `timestamp_us=` / `timestamp_ms=`）
与 OBIS（`obis=` / `code=`），或裸字段形式（`peak 400 timestamp
1700000000 obis 1.8.0`）；peak 须为有限数值且不小于 0，timestamp
须为有限数值且落在 `[0, 9223372036854775807]`（支持 `us` / `ms`
/ `s` 后缀剥离），OBIS 须为 SML 六组形式 `a-b:c.d.e*f`（各组
0..255）或 3..6 组点分形式）。负峰值、时间戳越界（负数或大于
9223372036854775807）、坏 OBIS（`999.8.0`、仅 2 组 `1.8`）、坏
数值或缺字段均使整轮 FAIL，PASS 要求至少一条合法报告且无无效
候选行。首版裸字段 fixture 发现锚点 `PEAK` 吞掉首字段标签
（`peak 0 ...` 被判缺 peak），改为锚点起算 rest 后复测通过。
`python3 -m py_compile` 通过；dry-run（无参数 / `--file` /
`--port`）均 `exit:0`；合成 PASS（4 条：标注形式 OBIS `1.8.0`、
别名 `peak_value=`/`ts=`/`code=` 与 SML 六组码
`1-0:16.7.0*255`、裸字段形式 peak=0 / timestamp=0、别名
`timestamp_us=` 与带单位 OBIS `1.8.1(W)`，报告 peaks
400.0/1234.5/0.0/42.0、timestamps
1700000000.0/987654321.0/0.0/1000000.0）`exit:0`；负峰值 -1、
坏 OBIS `999.8.0` 与 `1.8`、负时间戳 -1、超限时间戳
9223372036854775808、时间戳 `abc`、峰值 `abc`、峰值 `inf`、
缺字段（obis / timestamp）、一条合法 + 一条负峰值混合、空文件、
无 token 均 FAIL（exit 1）；缺失文件、非 UTF-8 文件、无
`--port`/`--file`、`--baud 0`、`--duration 0`、不存在端口、未知
参数 ERROR（exit 2）。脚本 8224 字节。`tools/README.md` 已补索引
行与小节。
Verdict. VERIFIED

### 262. 全部 tools 脚本 dry-run 回归

Evidence. `python3 -m py_compile tools/*.py` 通过
（输出 `PY-COMPILE-ALL-OK`）。全部 114 个 Python 脚本
dry-run：`serial-echo-check.py` 以
`--port /dev/ttyUSB0 --dry-run` 复核 `exit:0`，其余裸
`--dry-run` 均 `exit:0`，汇总 `python total=114 fail=0`。
5 个 `.sh` 脚本同样需参数：`esp32-flash.sh` /
`esp32-monitor.sh`（`--port /dev/ttyUSB0`）/
`stm32-flash.sh`（`--elf build/firmware.elf`）/
`i2c-probe.sh --bus 0` / `wifi-scan.sh --iface wlo1`
均 `exit:0`，未触碰板子。
Verdict. VERIFIED

### 263. Round 76 实例的真实硬件验证

Evidence. 未运行：本机无 Round 76 目标硬件
（`elv1-peak` 的 ESP32-S3 实例未确认），未烧录任何
实例固件；新脚本仅用合成文件。真实串口峰值报告、峰值
OBIS 值与峰值发生时间戳未实测。
Verdict. INCONCLUSIVE

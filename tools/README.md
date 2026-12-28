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

## 边界

- `build/`、固件二进制、vendor SDK 不进 git（见根 `.gitignore`）。
- 脚本只封装命令，不替代操作者的烧录 / 复位动作。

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

# 决策轨迹 — decision-trail.md

## 基线决定（2026-12-28）

Evidence. 仓库初始状态为单个 `Initial commit`（`e9e3580`），仅含 `LICENSE` 与 `README.md`。本地探查：`~/esp/esp-idf` 存在且 `~/.espressif/tools` 已安装 xtensa-esp-elf 等工具；`cmake`、`python3`（pyserial 3.5）、`esptool.py` 可用；`arm-none-eabi-gcc`、`openocd`、`st-flash` 未在 PATH 中。基线文件（`AGENTS.md`、`docs/project-context/instructions.md`、`docs/project-context/notes.md`、`docs/decision-trail.md`、`docs/decisions.tsv`、`README.md`、`.gitignore`）已创建并提交。

Verdict. VERIFIED（基线文件已创建并提交；工具链缺口已记录为待 Lead 确认，见 notes.md）。

未运行的验证：`idf.py build` 与 STM32 构建均未运行（无实例代码），明说未运行。

## Round 1 — lane-tools（2026-12-28）

Evidence. lane-tools 提交 `f0c832f`（基于 `888bcca`），6 个文件：`tools/esp32-flash.sh`、`tools/esp32-monitor.sh`、`tools/stm32-flash.sh`、`tools/serial-echo-check.py`、`tools/README.md`、`docs/decisions/lane-tools.md`。Lead 合并后验证：`bash -n` 与 `py_compile` 全部 SYNTAX-OK；`esp32-flash.sh` 与 `stm32-flash.sh` 的 dry-run 退出并打印用法，未触板。

Verdict. VERIFIED（dry-run 与无设备行为）；INCONCLUSIVE（真实烧录、真实回显、STM32 工具链可用性未运行，未凭猜测升级）。

## Round 1 — lane-stm32（2026-12-28）

Evidence. lane-stm32 提交 `7ab39d27`（基于 `888bcca`），7 个文件：`examples/stm32f4/blink/` 与 `examples/stm32f4/uart-echo/` 的 HAL 骨架与 `docs/decisions/lane-stm32.md`。工具链探查：`arm-none-eabi-gcc`、`openocd`、`st-flash` 均 NOT FOUND，STM32Cube/HAL SDK 未找到；未安装工具链，未构建。

Verdict. INCONCLUSIVE（骨架未构建、硬件行为未验证；工具链安装路径待 owner 决定）。

## Round 1 — lane-esp32（2026-12-28）

Evidence. lane-esp32 提交 `ae6564f`（基于 `888bcca`），13 个文件：`examples/esp32s3/blink/` 与 `examples/esp32s3/uart-echo/` 的 ESP-IDF 项目与 `docs/decisions/lane-esp32.md`。lane 构建：ESP-IDF v5.5.6，`idf.py build` 两个实例 exit 0，`blink.bin` 0x28d10 字节、`uart_echo.bin` 0x2dfd0 字节。Lead 合并后复跑两个构建，均成功（flash 提示输出），未烧录、未复位。

Verdict. VERIFIED（构建 only）；INCONCLUSIVE（硬件行为未烧录验证：LED 时序与 UART 回显未观测）。

## Round 2 — lane-stm32（2026-12-28）

Evidence. lane-stm32 提交 `5c50b31`（基于 `cce5759`），14 个文件。宿主是 Arch/Omarchy（无 apt），用 `pacman` 安装 `arm-none-eabi-gcc` 16.2.0-1 与 `openocd` 1:0.12.0-6（另装 `arm-none-eabi-newlib`）；STM32CubeF4 下载到 `~/stm32-hal/`（HEAD `fedbbfd`），SDK 未提交。两个实例 `cmake --build` 成功，ELF 32-bit ARM。Lead 合并后用绝对路径 `CMAKE_TOOLCHAIN_FILE` 复跑两个构建，均成功。

Verdict. VERIFIED（工具链安装与构建）；INCONCLUSIVE（硬件烧录与行为未验证）。

## Round 3 — lane-stm32（2026-12-28）

Evidence. lane-stm32 提交 `3794691`（基于 `0e52747`），22 个文件：`gpio-interrupt`（PA0 EXTI）、`pwm`（TIM2 CH2 PA1）、`adc`（ADC1 CH4 PA4）、`i2c`（I2C1 扫描 0x20–0x7F）。Lead 合并后复跑四个构建，均 `[100%] Built target` 成功；Round 2 的 blink/uart-echo 在共享 hal_conf 变更后由 lane 重建干净。

Verdict. VERIFIED（构建）；INCONCLUSIVE（硬件行为未烧录验证）。

## Round 3 — lane-esp32（2026-12-28）

Evidence. lane-esp32 提交 `b7e83c9`（基于 `0e52747`），25 个文件：`gpio-interrupt`（GPIO 14）、`pwm`（GPIO 13，4000 Hz）、`adc`（GPIO 1，ADC1 CH0）、`i2c`（SDA 8 / SCL 9，100 kHz 扫描）。Lead 合并后复跑四个 `idf.py build`，均 exit 0 且零 warning。

Verdict. VERIFIED（构建）；INCONCLUSIVE（硬件行为未烧录验证）。

## Round 4 — lane-stm32（2026-12-28）

Evidence. lane-stm32 提交 `ea5270b`（基于 `4fc6a80`），12 个文件：`spi`（SPI1 自检，PA7/PA6/PA5/PA4）与 `tim`（TIM2 约 1 Hz 中断）。Lead 合并后复跑两个构建，均 `[100%] Built target` 成功。

Verdict. VERIFIED（构建）；INCONCLUSIVE（硬件行为未烧录验证）。

## Round 4 — lane-esp32（2026-12-28）

Evidence. lane-esp32 提交 `52ada84`（基于 `4fc6a80`），19 个文件：`spi`（回环自检）、`wifi`（占位 SSID/密码 + HTTP GET）、`ble`（NimBLE 广播）。Lead 合并后复跑三个 `idf.py build`，均 exit 0 且零 warning。

Verdict. VERIFIED（构建）；INCONCLUSIVE（硬件行为未烧录验证；wifi 用占位凭据）。

## Round 6 — lane-stm32 (PR #3, 2026-12-28)

Evidence. PR #3 https://github.com/lumincc/ESP32-STM32-Projects/pull/3, branch `lumin/lane-stm32-r6` cut from origin/main `e58b451`, commit `9e34e76` (11 files: bmp388 and lis3dsh-spi, all in exclusive paths). Parent re-verified builds in the lane worktree: bmp388 `[100%] Built target`, ELF ARM text 51360, data 9, bss 1188; lis3dsh-spi `[100%] Built target`, ELF ARM text 36108, data 9, bss 1188 — matching PR claims. Toolchain confirmed: arm-none-eabi-gcc 16.2.0, openocd 0.12.0, SDK `$HOME/stm32-hal/STM32CubeF4`; st-flash NOT FOUND. PR merged via `gh pr merge` (merge commit `8cd6451`, 2026-12-28T11:20:49Z).

Verdict. VERIFIED (build only); INCONCLUSIVE (hardware: BMP388 availability, chip ID, WHO_AM_I, axis/pressure readings not run; no flash/reset).

## Round 6 — lane-tools (PR #2, 2026-12-28)

Evidence. PR #2 https://github.com/lumincc/ESP32-STM32-Projects/pull/2, branch `lumin/lane-tools-r6` cut from origin/main `e58b451`, commit `ce6b2d4` (4 files: tools/ble-scan.py, tools/i2c-probe.sh, tools/README.md, docs/decisions/lane-tools.md, all in exclusive paths). Parent re-verified in the lane worktree: `bash -n tools/*.sh` and `python3 -m py_compile tools/*.py` OK; `ble-scan.py --dry-run` exit 0; `i2c-probe.sh --bus 0` dry-run exit 0; `--bus 99 --probe` exit 1; no `--bus` exit 2; `--bus 0 --probe` exit 0 (host bus table); `ble-scan.py --duration 3` exit 0, 0 devices. PR merged via `gh pr merge` (merge commit `54e2b9d`, 2026-12-28T11:23:19Z).

Verdict. VERIFIED (dry-run / read-only behavior); INCONCLUSIVE (real flashing, sensor hardware hits, BLE broadcast not run).
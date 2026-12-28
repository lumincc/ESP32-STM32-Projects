# lane-esp32 — Round 1 decisions

Baseline: `git reset --hard main` on branch `lumin/lane-esp32`
(`HEAD` before this commit: `888bcca` — "Round 1 briefs"). ESP-IDF
`v5.5.6` at `~/esp/esp-idf`. No flashing or reset was performed.

## 1. blink builds for esp32s3

Evidence. In `examples/esp32s3/blink/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/blink.bin` (`0x28d10` bytes; smallest app partition
`0x100000`, `0xd72f0` bytes / 84% free). CMake reported:
`IDF_TARGET is not set, guessed 'esp32s3' from sdkconfig
.../blink/sdkconfig.defaults`.
Generated `build/config/sdkconfig.h` contains
`CONFIG_IDF_TARGET "esp32s3"`, `CONFIG_BLINK_GPIO 13`,
`CONFIG_BLINK_PERIOD_MS 500`. `main/main.c` toggles the GPIO
with `vTaskDelay(CONFIG_BLINK_PERIOD_MS / portTICK_PERIOD_MS)`
and logs each state with `ESP_LOGI`.

Verdict. VERIFIED (build only). Hardware blinking was not
flashed or observed; that remains untested here.

## 2. uart-echo builds for esp32s3

Evidence. In `examples/esp32s3/uart-echo/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/uart_echo.bin` (`0x2dfd0` bytes; smallest app partition
`0x100000`, `0xd2030` bytes / 82% free). CMake reported:
`IDF_TARGET is not set, guessed 'esp32s3' from sdkconfig
.../uart-echo/sdkconfig.defaults`.
Generated `build/config/sdkconfig.h` contains
`CONFIG_IDF_TARGET "esp32s3"`, `CONFIG_UART_ECHO_PORT_NUM 1`,
`CONFIG_UART_ECHO_BAUD_RATE 115200`, `CONFIG_UART_ECHO_TXD 17`,
`CONFIG_UART_ECHO_RXD 16`, `CONFIG_UART_ECHO_TASK_STACK_SIZE 3072`.
`main/main.c` installs the UART driver, sets TX/RX pins, reads
bytes with `uart_read_bytes`, and writes them back with
`uart_write_bytes`.

Verdict. VERIFIED (build only). UART echo on hardware was not
flashed or observed; that remains untested here.

## 3. Hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run
in either instance directory. Flashing and reset are operator
actions under the read-only board rule.

Verdict. INCONCLUSIVE. LED toggling on GPIO 13, 500 ms timing,
and byte echo on UART1 (GPIO 17 TX / GPIO 16 RX) are build-only
claims until an operator flashes and observes each board.

## 4. Generated artifacts excluded

Evidence. `git status` shows both `build/` trees ignored by
`.gitignore` (`**/build/`). Generated `sdkconfig` files (not
`sdkconfig.defaults`) are left untracked; they regenerate from
`sdkconfig.defaults` on build.

Verdict. VERIFIED (repository hygiene for this commit).

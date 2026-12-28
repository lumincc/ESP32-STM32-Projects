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

# lane-esp32 — Round 3 decisions

Baseline: `git reset --hard main` on branch `lumin/lane-esp32`
(`HEAD` before this commit: `0e52747` — "Round 3 briefs"). ESP-IDF
`v5.5.6` at `~/esp/esp-idf`. No flashing or reset was performed.
First build attempt of gpio-interrupt failed on
`ESP_INTR_FLAG_DEFAULT` undeclared (a local define in the upstream
example, not a global); fixed by passing `0` to
`gpio_install_isr_service` and rebuilt successfully. All four
builds then reported zero `warning:` lines.

## 5. gpio-interrupt builds for esp32s3

Evidence. In `examples/esp32s3/gpio-interrupt/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0 after
the fix. Output ended with `Project build complete.` and generated
`build/gpio_interrupt.bin` (`0x29b60` bytes; smallest app
partition `0x100000`, `0xd64a0` bytes / 84% free). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`
and `CONFIG_GPIO_INTERRUPT_GPIO 14`. `main/main.c` configures a
pull-up input with `GPIO_INTR_ANYEDGE`, posts interrupts from the
ISR to a queue, and logs each trigger with `ESP_LOGI`.

Verdict. VERIFIED (build only). Button presses on hardware were
not flashed or observed; that remains untested here.

## 6. pwm builds for esp32s3

Evidence. In `examples/esp32s3/pwm/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/pwm.bin` (`0x2a3d0` bytes; smallest app partition
`0x100000`, `0xd5c30` bytes / 84% free). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_PWM_GPIO 13`, `CONFIG_PWM_FREQUENCY_HZ 4000`.
`main/main.c` configures LEDC timer 0, low-speed mode, channel 0,
13-bit duty, ramps the duty up and down, and logs each step with
`ESP_LOGI`.

Verdict. VERIFIED (build only). LED breathing on hardware was not
flashed or observed; that remains untested here.

## 7. adc builds for esp32s3

Evidence. In `examples/esp32s3/adc/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/adc.bin` (`0x2c000` bytes; smallest app partition
`0x100000`, `0xd4000` bytes / 83% free). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_ADC_GPIO 1`, `CONFIG_ADC_INTERVAL_MS 1000`.
`main/main.c` reads ADC1 channel 0 (GPIO 1, per
`ADC1_GPIO1_CHANNEL` in `soc/esp32s3/include/soc/adc_channel.h`)
with `adc_oneshot_read`, converts raw values with the calibration
scheme when available, and logs raw/voltage values with `ESP_LOGI`.

Verdict. VERIFIED (build only). Voltage readings on hardware were
not flashed or observed; that remains untested here.

## 8. i2c builds for esp32s3

Evidence. In `examples/esp32s3/i2c/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/i2c_scan.bin` (`0x2ccb0` bytes; smallest app partition
`0x100000`, `0xd3350` bytes / 83% free). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_I2C_SDA_GPIO 8`, `CONFIG_I2C_SCL_GPIO 9`,
`CONFIG_I2C_FREQUENCY_HZ 100000`,
`CONFIG_I2C_SCAN_INTERVAL_MS 10000`. `main/main.c` creates an
I2C master bus on I2C_NUM_0 and probes addresses 0x20-0x7F with
`i2c_master_probe`, logging each responding address with `ESP_LOGI`.

Verdict. VERIFIED (build only). Device discovery on hardware was
not flashed or observed; that remains untested here.

## 9. Round 3 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run in
any of the four instance directories. Flashing and reset are
operator actions under the read-only board rule.

Verdict. INCONCLUSIVE. GPIO 14 interrupt triggers, LEDC breathing
on GPIO 13, ADC voltage on GPIO 1, and I2C scan results are
build-only claims until an operator flashes and observes each
board. In particular, an I2C scan finding no devices would be
INCONCLUSIVE — it does not prove no device is wired up.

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

# lane-esp32 — Round 4 decisions

Baseline: `git reset --hard main` on branch `lumin/lane-esp32`
(`HEAD` before this commit: `4fc6a80` — "Round 4 briefs"). ESP-IDF
`v5.5.6` at `~/esp/esp-idf`. No flashing or reset was performed.
First build attempt of wifi failed on `esp_register_event_handler`
implicit declaration (removed in ESP-IDF 5.5); fixed by using
`esp_event_handler_register` and rebuilt successfully. All three
builds then reported zero `warning:` lines.

## 10. spi builds for esp32s3

Evidence. In `examples/esp32s3/spi/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/spi_loopback.bin` (`0x31240` bytes; smallest app partition
`0x100000`, `0xcedc0` bytes / 81% free). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_SPI_MOSI_GPIO 11`, `CONFIG_SPI_MISO_GPIO 9`,
`CONFIG_SPI_SCK_GPIO 12`, `CONFIG_SPI_CS_GPIO 10`,
`CONFIG_SPI_CLOCK_HZ 1000000`. `main/main.c` initializes SPI2
with `spi_bus_initialize`, adds a device with CS GPIO 10, and
repeatedly transmits a 16-byte pattern with
`spi_device_polling_transmit`, logging TX/RX and match/mismatch
with `ESP_LOGI`.

Verdict. VERIFIED (build only). Loopback behaviour on hardware was
not flashed or observed; without a MOSI-to-MISO jumper the
mismatch result is INCONCLUSIVE, not proof the bus works.

## 11. wifi builds for esp32s3

Evidence. In `examples/esp32s3/wifi/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0 after
the fix. Output ended with `Project build complete.` and generated
`build/wifi_http_get.bin` (`0xb96c0` bytes; smallest app partition
`0x100000`, `0x46940` bytes / 28% free). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_WIFI_SSID "YOUR_SSID"`, `CONFIG_WIFI_PASSWORD
"YOUR_PASSWORD"`, `CONFIG_WIFI_MAX_RETRY 5`,
`CONFIG_WIFI_HTTP_HOST "example.com"`,
`CONFIG_WIFI_HTTP_PORT "80"`. `main/main.c` connects as a station
with `esp_wifi_connect` and performs an HTTP GET with plain
sockets after `IP_EVENT_STA_GOT_IP`.

Verdict. VERIFIED (build only). Connection and HTTP GET were not
flashed or observed; SSID/password are placeholders until the
owner provides real configuration.

## 12. ble builds for esp32s3

Evidence. In `examples/esp32s3/ble/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/ble_gatt.bin` (`0x79520` bytes; smallest app partition
`0x100000`, `0x86ae0` bytes / 53% free). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_BT_NIMBLE_ENABLED 1`,
`CONFIG_BLE_DEVICE_NAME "lane-esp32-ble"`. `main/main.c` starts
NimBLE, registers a GATT service (UUID 0x1234) with one readable
characteristic (UUID 0x5678), and starts advertising on stack
sync.

Verdict. VERIFIED (build only). Advertising and characteristic
reads on hardware were not flashed or observed.

## 13. Round 4 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run in
any of the three instance directories. Flashing and reset are
operator actions under the read-only board rule.

Verdict. INCONCLUSIVE. SPI loopback, WiFi connection + HTTP GET
(with placeholder credentials), and BLE advertising are build-only
claims until an operator flashes and observes each board.

# lane-esp32 — Round 5 decisions

Baseline: `git reset --hard main` on branch `lumin/lane-esp32`
(`HEAD` before this commit: `d952b5a` — "Integrate lane-esp32
round 4"). Documentation only — no code changes. Standard:
`docs/project-context/doc-standard.md` (purpose, principle,
wiring, expected behaviour, build, flashing & verification,
status; relative paths, no lane worktree absolute paths).

## 14. README completeness for the six Round 1/3 instances

Evidence. Each of `examples/esp32s3/blink/README.md`,
`uart-echo/README.md`, `gpio-interrupt/README.md`,
`pwm/README.md`, `adc/README.md`, and `i2c/README.md` now has
exactly the seven `##` sections required by the standard:
目的、原理、接线、预期行为、构建、烧录与验证、状态. Build
commands use relative paths (`cd examples/esp32s3/<name>` then
`source ~/esp/esp-idf/export.sh` and `idf.py build`); `grep`
for `home/lumin/orca` in these READMEs found no absolute lane
paths. `git diff --stat` shows only these 6 README files changed
(327 insertions, 107 deletions); no `.c`, `CMakeLists.txt`,
`Kconfig.projbuild`, or `sdkconfig.defaults` files were touched.
uart-echo's verification section cites
`tools/serial-echo-check.py`. `git ls-files` contains no `build/`
or generated `sdkconfig` entries; local `build/` trees for the
six instances were deleted, and `git check-ignore` confirms
`build/` is ignored by `.gitignore` (`**/build/`).

Verdict. VERIFIED (documentation completeness only). Hardware
behaviour for all six instances remains INCONCLUSIVE; no
`idf.py flash`, `idf.py monitor`, or reset was run in this round.

## 15. Generated artifacts excluded

Evidence. `git status` after cleanup shows only the 6 README
modifications (plus this decision file). `build/` and generated
`sdkconfig` files are absent from the working tree for the six
instances.

Verdict. VERIFIED (repository hygiene for this commit).

# lane-esp32 — Round 5 follow-up (Round 4 READMEs)

Baseline: `git reset --hard main` on branch `lumin/lane-esp32`
(`HEAD` before this commit: `2f3f9b2` — "Record round 5
lane-esp32 integration"). Documentation only — no code changes.
The Round 5 brief covered only the six Round 1/3 instances; the
coordinator's follow-up status message asked for the Round 4
instances' READMEs to be brought to the same standard.

## 16. README completeness for spi, wifi, ble

Evidence. Each of `examples/esp32s3/spi/README.md`,
`wifi/README.md`, and `ble/README.md` now has exactly the seven
`##` sections required by `docs/project-context/doc-standard.md`:
目的、原理、接线、预期行为、构建、烧录与验证、状态. Build
commands use relative paths (`cd examples/esp32s3/<name>` then
`source ~/esp/esp-idf/export.sh` and `idf.py build`); `grep`
for `home/lumin/orca` in these READMEs found no absolute lane
paths. `git diff --stat` shows only these 3 README files changed
(174 insertions, 67 deletions); no `.c`, `CMakeLists.txt`,
`Kconfig.projbuild`, or `sdkconfig.defaults` files were touched.
The local `build/` trees for spi, wifi, and ble were deleted,
and no `build/` or generated `sdkconfig` entries are tracked.

Verdict. VERIFIED (documentation completeness only). Hardware
behaviour for spi, wifi, and ble remains INCONCLUSIVE; no
`idf.py flash`, `idf.py monitor`, or reset was run in this round.

# lane-esp32 — Round 6 decisions

Branch: `lumin/lane-esp32-r6` cut from `origin/main` (`24e91f9`).
ESP-IDF `v5.5.6` at `~/esp/esp-idf`. No flashing or reset was
performed. First SSD1306 build failed on hex values in Kconfig
`int` symbols; fixed by using decimal defaults (60/104) and
rebuilt. Second SSD1306 build had one unused-function warning;
removed the unused helper and rebuilt. All three final builds
reported `Project build complete.` and zero `warning:` lines.

## 17. dht11-ble builds for esp32s3

Evidence. In `examples/esp32s3/dht11-ble/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/dht11_ble.bin` (`0x7ab90` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_BT_NIMBLE_ENABLED 1`, `CONFIG_DHT11_GPIO 4`,
`CONFIG_DHT11_SAMPLE_INTERVAL_MS 2000`,
`CONFIG_DHT11_BLE_DEVICE_NAME "lane-esp32-dht11"`. `main/main.c`
bit-bangs DHT11 on GPIO 4 (18 ms start pulse, `esp_timer`
pulse-width decoding, checksum), publishes the last sample as
`hum=...,temp=...` through a NimBLE GATT service (UUID 0x1234)
with a Read+Notify characteristic (UUID 0x5678), and notifies
with `ble_gatts_notify_custom` on subscription. Independently
rewritten from the MIT reference `devan-maindhan/esp32s3-ble-transmission`.

Verdict. VERIFIED (build only). DHT11 readings and BLE Read/Notify
on hardware were not flashed or observed.

## 18. ssd1306-oled builds for esp32s3

Evidence. In `examples/esp32s3/ssd1306-oled/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0 after
the two fixes. Output ended with `Project build complete.` and
generated `build/ssd1306_oled.bin` (`0x2d8f0` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_SSD1306_SDA_GPIO 8`, `CONFIG_SSD1306_SCL_GPIO 9`,
`CONFIG_SSD1306_FREQUENCY_HZ 400000`,
`CONFIG_SSD1306_I2C_ADDR 60` (0x3C), `CONFIG_SSD1306_WIDTH 128`,
`CONFIG_SSD1306_HEIGHT 64`. `main/main.c` drives the SSD1306
directly with I2C master commands (init sequence, 0x21/0x22
addressing, 0x40 data) and a 128x64 framebuffer refreshed every
500 ms. `NOTICE.md` attributes the upstream MIT reference
`golden-courtyard/oled_ssd1306_portable` (source material from
Jiangxi/Jiangxie technology); the implementation is an independent
rewrite.

Verdict. VERIFIED (build only). Display output on hardware was
not flashed or observed.

## 19. mpu6050 builds for esp32s3

Evidence. In `examples/esp32s3/mpu6050/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/mpu6050.bin` (`0x2e2d0` bytes; smallest app partition
`0x100000`, `0xd1d30` bytes / 82% free). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_MPU6050_SDA_GPIO 8`, `CONFIG_MPU6050_SCL_GPIO 9`,
`CONFIG_MPU6050_I2C_FREQUENCY_HZ 400000`,
`CONFIG_MPU6050_I2C_ADDR 104` (0x68),
`CONFIG_MPU6050_SAMPLE_HZ 100`, `CONFIG_MPU6050_CALIB_SAMPLES 200`.
`main/main.c` verifies WHO_AM_I (0x75), configures ±2 g / ±250
deg/s, averages 200 gyro samples for zero offsets, then reads
14 bytes from 0x3B at 100 Hz and fuses accelerometer angles with
gyro integration using a complementary filter (alpha 0.98).
Independently rewritten from the MIT reference
`Hanhtoiday/esp32s3-mpu6050-uav3` (`main/` only).

Verdict. VERIFIED (build only). WHO_AM_I, calibration, and
Roll/Pitch on hardware were not flashed or observed.

## 20. Round 6 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run in
any of the three instance directories. Flashing and reset are
operator actions under the read-only board rule.

Verdict. INCONCLUSIVE. DHT11 readings and BLE notifications,
SSD1306 framebuffer display, and MPU6050 complementary-filter
angles are build-only claims until an operator flashes and
observes each board.

## 21. README completeness and artifacts excluded

Evidence. Each of the three new READMEs has exactly the seven
`##` sections required by `docs/project-context/doc-standard.md`.
Build commands use relative paths; `grep` for `home/lumin/orca`
in the new READMEs found no absolute lane paths. `git status`
after removing local `build/` trees and generated `sdkconfig`
files shows only the new instance files and this decision file;
`git check-ignore` confirms `build/` is ignored by `.gitignore`.

Verdict. VERIFIED (documentation completeness and repository
hygiene for this commit).

# lane-esp32 — Round 7 decisions

Branch: `lumin/lane-esp32-r7` cut from `origin/main` (`7393322`).
ESP-IDF `v5.5.6` at `~/esp/esp-idf`. No flashing or reset was
performed. Hardware availability for DHT20 and PMW3901 modules
was not confirmed by the owner in this round, so hardware
behaviour stays INCONCLUSIVE. All three builds reported
`Project build complete.` and zero `warning:` lines.

## 22. wifi-rssi builds for esp32s3

Evidence. In `examples/esp32s3/wifi-rssi/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/wifi_rssi.bin` (`0xb7e30` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_WIFI_RSSI_AP_SSID "lane-esp32-rssi"`,
`CONFIG_WIFI_RSSI_AP_PASSWORD "rssi-demo-2026"` (a demo value,
not a default credential — README instructs changing it),
`CONFIG_WIFI_RSSI_AP_CHANNEL 1`,
`CONFIG_WIFI_RSSI_SCAN_INTERVAL_MS 5000`,
`CONFIG_WIFI_RSSI_CALIB_DISTANCE_M 2`. `main/main.c` runs in
APSTA mode, scans APs with `esp_wifi_scan_start` /
`esp_wifi_scan_get_ap_records`, fits the path-loss exponent
over a 10-second calibration at the configured distance, and
serves an HTTP page (port 80) with SSID/BSSID/RSSI and
estimated distance. Independently rewritten from the MIT
reference `ozkanerbatuhan/ESP32-Wi-Fi-Positioning`.

Verdict. VERIFIED (build only). AP scanning, HTTP page, and
distance estimates were not flashed or observed.

## 23. dht20 builds for esp32s3

Evidence. In `examples/esp32s3/dht20/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/dht20.bin` (`0x2db10` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_DHT20_SDA_GPIO 8`, `CONFIG_DHT20_SCL_GPIO 9`,
`CONFIG_DHT20_I2C_FREQUENCY_HZ 100000`,
`CONFIG_DHT20_I2C_ADDR 104` (0x68),
`CONFIG_DHT20_SAMPLE_INTERVAL_MS 2000`. `main/main.c` writes
trigger byte 0x2C, waits 100 ms, reads 6 bytes, and converts
with humidity = raw/65535*100 and temperature =
raw/65535*200-50, printing every 2 seconds from a FreeRTOS
task. Independently rewritten from the MIT references
`wernervanmele/esp-idf-dht20` and
`antonholovchenko35/esp-idf-ds3231` (component style).

Verdict. VERIFIED (build only). DHT20 readings were not
flashed or observed; module availability is unconfirmed.

## 24. pmw3901 builds for esp32s3

Evidence. In `examples/esp32s3/pmw3901/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/pmw3901.bin` (`0x312b0` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_PMW3901_SCK_GPIO 12`, `CONFIG_PMW3901_MOSI_GPIO 11`,
`CONFIG_PMW3901_MISO_GPIO 13`, `CONFIG_PMW3901_CS_GPIO 10`,
`CONFIG_PMW3901_CLOCK_HZ 1000000`,
`CONFIG_PMW3901_SAMPLE_HZ 50`. `main/main.c` checks Product
ID 0x0D (expect 0xA3), then reads Motion (0x02) and Delta
X/Y (0x04-0x07) at 50 Hz over SPI2. Independently rewritten
from the MIT reference `landesou/esp32s3-pmw3901-flow`.

Verdict. VERIFIED (build only). Product ID, motion, and flow
deltas were not flashed or observed; module availability is
unconfirmed.

## 25. Round 7 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run
in any of the three instance directories. Flashing and reset
are operator actions under the read-only board rule.

Verdict. INCONCLUSIVE. WiFi RSSI scanning and HTTP page,
DHT20 readings, and PMW3901 flow deltas are build-only
claims until an operator flashes and observes each board.

## 26. README completeness and artifacts excluded

Evidence. Each of the three new READMEs has exactly the seven
`##` sections required by `docs/project-context/doc-standard.md`.
Build commands use relative paths; `grep` for `home/lumin/orca`
in the new READMEs found no absolute lane paths. `git status`
after removing local `build/` trees and generated `sdkconfig`
files shows only the new instance files and this decision file.

Verdict. VERIFIED (documentation completeness and repository
hygiene for this commit).

# lane-esp32 — Round 8 decisions

Branch: `lumin/lane-esp32-r8` cut from `origin/main` (`39dcf1b`).
ESP-IDF `v5.5.6` at `~/esp/esp-idf`. No flashing or reset was
performed. Hardware availability for DS3231, NTC 10kΩ, and the
potentiometer was not confirmed by the owner in this round, so
hardware behaviour stays INCONCLUSIVE. First adc-ntc build
failed on missing `esp_adc` in PRIV_REQUIRES; fixed and
rebuilt. ESP-IDF 5.5 deprecated `ADC_ATTEN_DB_11` (alias of
12 dB), so adc-ntc uses 12 dB — the same physical setting.
First dma-pwm build failed on removed `ledc_timer_enable` and
an unused variable; fixed by relying on `ledc_timer_config`
and `ledc_update_duty`, then rebuilt. All three final builds
reported `Project build complete.` and zero `warning:` lines.

## 27. ds3231 builds for esp32s3

Evidence. In `examples/esp32s3/ds3231/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/ds3231.bin` (`0x2ded0` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_DS3231_SDA_GPIO 8`, `CONFIG_DS3231_SCL_GPIO 9`,
`CONFIG_DS3231_I2C_FREQUENCY_HZ 100000`,
`CONFIG_DS3231_I2C_ADDR 104` (0x68),
`CONFIG_DS3231_PRINT_INTERVAL_MS 1000`. `main/main.c` sets
the square wave to 1 Hz and 32 kHz off, writes both alarms,
reads status, digital calibration (0x2A), BCD time and
temperature every second. Independently rewritten from the
MIT reference `antonholovchenko35/esp-idf-ds3231`.

Verdict. VERIFIED (build only). Time, alarms, square wave,
and temperature were not flashed or observed.

## 28. adc-ntc builds for esp32s3

Evidence. In `examples/esp32s3/adc-ntc/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0 after
the dependency fix. Output ended with `Project build complete.`
and generated `build/adc_ntc.bin` (`0x2c330` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_ADC_NTC_GPIO 2`, `CONFIG_ADC_NTC_ATTEN_DB 12`
(12 dB, the ESP-IDF 5.5 equivalent of the brief's 11 dB),
`CONFIG_ADC_NTC_INTERVAL_MS 1000`. `main/main.c` reads
ADC1 channel 1 (GPIO 2, per `ADC1_GPIO2_CHANNEL`) with
`adc_oneshot_read`, converts with calibration, then computes
temperature from a 10kΩ divider with Steinhart-Hart
(B=3950). Independently rewritten from the MIT reference
`gauravkumar2424/esp32s3-adc-driver`.

Verdict. VERIFIED (build only). NTC temperature readings were
not flashed or observed; NTC availability is unconfirmed.

## 29. dma-pwm builds for esp32s3

Evidence. In `examples/esp32s3/dma-pwm/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0 after
the fixes. Output ended with `Project build complete.` and
generated `build/dma_pwm.bin` (`0x32240` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_DMA_PWM_GPIO 13`, `CONFIG_DMA_PWM_ADC_GPIO 2`,
`CONFIG_DMA_PWM_FREQUENCY_HZ 5000`,
`CONFIG_DMA_PWM_ADC_FREQ_HZ 10000`. `main/main.c` uses
`adc_continuous` (DMA, ADC1 channel 1 / GPIO 2, 10000 Hz)
to average one frame and drives LEDC timer 0, low-speed
mode, channel 0, 13-bit duty at 5 kHz. Pins and DMA
configuration were checked against `ADC1_GPIO2_CHANNEL` and
the ESP-IDF continuous ADC example. Independently rewritten
from the MIT reference `AbanoubSalah/esp32-dma-pwm-controller`.

Verdict. VERIFIED (build only). PWM output and potentiometer
response were not flashed or observed; potentiometer
availability is unconfirmed.

## 30. Round 8 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run
in any of the three instance directories. Flashing and reset
are operator actions under the read-only board rule.

Verdict. INCONCLUSIVE. DS3231 time/alarm/square-wave,
NTC temperature, and DMA PWM output are build-only claims
until an operator flashes and observes each board.

## 31. README completeness and artifacts excluded

Evidence. Each of the three new READMEs has exactly the seven
`##` sections required by `docs/project-context/doc-standard.md`.
Build commands use relative paths; `grep` for `home/lumin/orca`
in the new READMEs found no absolute lane paths. `git status`
after removing local `build/` trees and generated `sdkconfig`
files shows only the new instance files and this decision file.

Verdict. VERIFIED (documentation completeness and repository
hygiene for this commit).

# lane-esp32 — Round 9 decisions

Branch: `lumin/lane-esp32-r9` cut from `origin/main` (`3f5a12f`).
ESP-IDF `v5.5.6` at `~/esp/esp-idf`. No flashing or reset was
performed. Hardware availability for the Heltec/SX1262 module,
I2S microphone/speaker, and INMP441/MAX98357 was not confirmed
by the owner in this round, so hardware behaviour stays
INCONCLUSIVE. First lora-sender build failed on missing
`esp_timer` in PRIV_REQUIRES; fixed. i2s-test and audio-node
used the wrong `i2s_channel_create` API; fixed with
`i2s_new_channel` (duplex TX/RX pair). All four final builds
reported `Project build complete.` and zero `warning:` lines.

## 32. lora-sx1262 sender and receiver build for esp32s3

Evidence. Sender: `source ~/esp/esp-idf/export.sh && idf.py build`
in `examples/esp32s3/lora-sx1262/sender/` exited 0, generated
`build/lora_sender.bin` (`0x34ba0` bytes). Receiver: same
command in `examples/esp32s3/lora-sx1262/receiver/` exited 0,
generated `build/lora_receiver.bin` (`0x31770` bytes). Both
`build/config/sdkconfig.h` files contain `CONFIG_IDF_TARGET
"esp32s3"`, `CONFIG_LORA_SCK_GPIO 12`, `CONFIG_LORA_MOSI_GPIO 11`,
`CONFIG_LORA_MISO_GPIO 13`, `CONFIG_LORA_CS_GPIO 10`,
`CONFIG_LORA_RESET_GPIO 14`, `CONFIG_LORA_BUSY_GPIO 15`,
`CONFIG_LORA_DIO1_GPIO 16`, `CONFIG_LORA_FREQ_MHZ 868`
(sender adds `CONFIG_LORA_TX_INTERVAL_MS 2000`). Pure C
`sx1262.c` drives SPI2: reset, Stand-by, frequency,
LoRa packet type, modulation (SF7/125 kHz/CR 4/5), packet
params, buffer write/SET_TX for the sender and SET_RX plus
DIO1 polling with packet length, buffer, RSSI and SNR reads
for the receiver. Independently rewritten from the MIT
reference `EnthusiasticEvil/ESP32S3_LoRa_driver`; pins were
checked against the Heltec-style layout (SPI2 + RESET/BUSY/DIO1).

Verdict. VERIFIED (build only). LoRa TX/RX on hardware was
not flashed or observed.

## 33. i2s-test builds for esp32s3

Evidence. In `examples/esp32s3/i2s-test/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/i2s_test.bin` (`0x2f6c0` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_I2S_TEST_BCLK_GPIO 5`, `CONFIG_I2S_TEST_WS_GPIO 6`,
`CONFIG_I2S_TEST_DOUT_GPIO 7`, `CONFIG_I2S_TEST_DIN_GPIO 17`,
`CONFIG_I2S_TEST_SAMPLE_RATE_HZ 16000`,
`CONFIG_I2S_TEST_SELF_TEST_MS 10000`. `main/main.c` creates a
duplex master pair with `i2s_new_channel`, writes a test
pattern and counts matching frames for 10 seconds (DOUT
shorted to DIN). Independently rewritten from the MIT
reference `ericlaiking/ESP32-I2S-Test-Tool` (.ino).

Verdict. VERIFIED (build only). Loopback self-test was not
flashed or observed.

## 34. audio-node builds for esp32s3

Evidence. In `examples/esp32s3/audio-node/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/audio_node.bin` (`0xbb2b0` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_AUDIO_NODE_BCLK_GPIO 5`, `CONFIG_AUDIO_NODE_WS_GPIO 6`,
`CONFIG_AUDIO_NODE_DOUT_GPIO 7`, `CONFIG_AUDIO_NODE_DIN_GPIO 17`,
`CONFIG_AUDIO_NODE_PEER_IP "192.168.1.100"`,
`CONFIG_AUDIO_NODE_UDP_PORT 5000` (SSID/password are
placeholders). `main/main.c` connects WiFi as STA, then
streams 16 kHz/16-bit frames from the INMP441 DIN over UDP
and writes them to the MAX98357 DOUT. MQTT is optional and
not implemented. Independently rewritten from the MIT
reference `shiq21185-cmyk/esp32s3-audio-node`.

Verdict. VERIFIED (build only). Audio capture, UDP stream,
and speaker playback were not flashed or observed.

## 35. Round 9 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run
in any of the four build directories. Flashing and reset are
operator actions under the read-only board rule.

Verdict. INCONCLUSIVE. LoRa TX/RX, I2S loopback self-test,
and audio-node streaming are build-only claims until an
operator flashes and observes each board.

## 36. README completeness and artifacts excluded

Evidence. Each of the three new READMEs has exactly the seven
`##` sections required by `docs/project-context/doc-standard.md`.
Build commands use relative paths; `grep` for `home/lumin/orca`
in the new READMEs found no absolute lane paths. `git status`
after removing local `build/` trees and generated `sdkconfig`
files shows only the new instance files and this decision file.

Verdict. VERIFIED (documentation completeness and repository
hygiene for this commit).

# lane-esp32 — Round 10 decisions

Branch: `lumin/lane-esp32-r10` cut from `origin/main` (`3d1a64b`).
ESP-IDF `v5.5.6` at `~/esp/esp-idf`. No flashing or reset was
performed. Hardware availability for the ST7735 128x128 module,
NEO-6M, and BNO085 was not confirmed by the owner in this
round, so hardware behaviour stays INCONCLUSIVE. First gnss
build failed on old UART enum names and `xTaskCreate` core
argument; fixed with `UART_DATA_8_BITS` / `UART_PARITY_DISABLE`
/ `UART_HW_FLOWCTRL_DISABLE` and `xTaskCreatePinnedToCore`.
All three final builds reported `Project build complete.` and
zero `warning:` lines.

## 37. st7735-menu builds for esp32s3

Evidence. In `examples/esp32s3/st7735-menu/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/st7735_menu.bin` (`0x31ce0` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_ST7735_SCK_GPIO 12`, `CONFIG_ST7735_MOSI_GPIO 11`,
`CONFIG_ST7735_CS_GPIO 10`, `CONFIG_ST7735_DC_GPIO 8`,
`CONFIG_ST7735_RST_GPIO 9`, `CONFIG_ST7735_BUTTON_GPIO 1`,
`CONFIG_ST7735_SWITCH_GPIO 2`, `CONFIG_ST7735_CLOCK_HZ 10000000`.
`main/main.c` drives the ST7735 directly with bare SPI
commands (DC GPIO 8, window 0x2A/0x2B, pixel data 0x2D,
RGB565), fills and borders two pages, toggles pages on
button GPIO 1 and dark/light mode on switch GPIO 2.
Independently rewritten from the MIT reference
`mgurlek/esp32-st7735-freertos-menu`.

Verdict. VERIFIED (build only). Display and button/switch
behaviour were not flashed or observed.

## 38. gnss-neo6m builds for esp32s3

Evidence. In `examples/esp32s3/gnss-neo6m/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0
after the fix. Output ended with `Project build complete.`
and generated `build/gnss_neo6m.bin` (`0x2e2f0` bytes).
Generated `build/config/sdkconfig.h` contains
`CONFIG_IDF_TARGET "esp32s3"`, `CONFIG_GNSS_UART_PORT 1`,
`CONFIG_GNSS_TX_GPIO 4`, `CONFIG_GNSS_RX_GPIO 5`,
`CONFIG_GNSS_PPS_GPIO 6`, `CONFIG_GNSS_BAUD_RATE 9600`.
`main/main.c` assembles NMEA sentences from UART1 and
prints RMC/GGA/GSA, notes the UBX sync header 0xB5 0x62,
and counts PPS rising edges; UART task pinned to core 0
and PPS task to core 1. Independently rewritten from the
MIT reference `JSerr5/esp32-s3-gnss-observatory`.

Verdict. VERIFIED (build only). NMEA/PPS on hardware were
not flashed or observed.

## 39. bno085 builds for esp32s3

Evidence. In `examples/esp32s3/bno085/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/bno085.bin` (`0x2df40` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_BNO085_SDA_GPIO 5`, `CONFIG_BNO085_SCL_GPIO 6`,
`CONFIG_BNO085_INT_GPIO 1`, `CONFIG_BNO085_RST_GPIO 2`,
`CONFIG_BNO085_I2C_ADDR 74` (0x4A),
`CONFIG_BNO085_I2C_FREQUENCY_HZ 400000`,
`CONFIG_BNO085_PRINT_INTERVAL_MS 1000`. `main/main.c`
resets the chip, reads chip ID (0x00, expect 0x0F) and
page ID (0x07), then reads the Sensor Hub (0x3E) every
second with the INT level. ADS1115 front-end and 3D
instrument are optional and not implemented. Independently
rewritten from the MIT reference `weixinzhou/esp32s3-bno085-imu`
(ESP-IDF v6.0.2).

Verdict. VERIFIED (build only). Chip ID and Sensor Hub
reads were not flashed or observed.

## 40. Round 10 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run
in any of the three instance directories. Flashing and reset
are operator actions under the read-only board rule.

Verdict. INCONCLUSIVE. ST7735 menu, GNSS NMEA/PPS, and
BNO085 register reads are build-only claims until an
operator flashes and observes each board.

## 41. README completeness and artifacts excluded

Evidence. Each of the three new READMEs has exactly the seven
`##` sections required by `docs/project-context/doc-standard.md`.
Build commands use relative paths; `grep` for `home/lumin/orca`
in the new READMEs found no absolute lane paths. `git status`
after removing local `build/` trees and generated `sdkconfig`
files shows only the new instance files and this decision file.

Verdict. VERIFIED (documentation completeness and repository
hygiene for this commit).

# lane-esp32 — Round 11 decisions

Branch: `lumin/lane-esp32-r11` cut from `origin/main` (`b5daaf4`).
ESP-IDF `v5.5.6` at `~/esp/esp-idf`. No flashing or reset was
performed. Hardware availability for the 128x64 HUB75 panel
and LSM6DSOX was not confirmed by the owner in this round, so
hardware behaviour stays INCONCLUSIVE. Both builds reported
`Project build complete.` and zero `warning:` lines.

## 42. hub75 builds for esp32s3

Evidence. In `examples/esp32s3/hub75/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/hub75.bin` (`0x30050` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_HUB75_CLK_GPIO 8`, `CONFIG_HUB75_LAT_GPIO 9`,
`CONFIG_HUB75_OE_GPIO 10`, `CONFIG_HUB75_DATA0_GPIO 11`,
`CONFIG_HUB75_PCLK_HZ 10000000`,
`CONFIG_HUB75_REFRESH_MS 500`. `main/main.c` creates a 16-bit
LCD_CAM i80 bus (GDMA-backed) with CLK/LAT/OE and DATA0-15,
draws a 128x64 1-bit framebuffer, and redraws every 500 ms
(target ~488 Hz refresh). Panel power is 5 V independent.
Independently rewritten from the MIT reference
`sande5h/matrix_panel` (ESP-IDF v6).

Verdict. VERIFIED (build only). Matrix display was not
flashed or observed.

## 43. lsm6dsox-ble builds for esp32s3

Evidence. In `examples/esp32s3/lsm6dsox-ble/`:
`source ~/esp/esp-idf/export.sh && idf.py build` exited 0.
Output ended with `Project build complete.` and generated
`build/lsm6dsox_ble.bin` (`0x7fb00` bytes). Generated
`build/config/sdkconfig.h` contains `CONFIG_IDF_TARGET "esp32s3"`,
`CONFIG_BT_NIMBLE_ENABLED 1`,
`CONFIG_LSM6DSOX_SDA_GPIO 8`, `CONFIG_LSM6DSOX_SCL_GPIO 9`,
`CONFIG_LSM6DSOX_INT_GPIO 10`, `CONFIG_LSM6DSOX_I2C_ADDR 68`
(0x44), `CONFIG_LSM6DSOX_I2C_FREQUENCY_HZ 400000`,
`CONFIG_LSM6DSOX_BLE_DEVICE_NAME "lane-esp32-lsm6dsox"`,
`CONFIG_LSM6DSOX_SAMPLE_INTERVAL_MS 100`. `main/main.c`
checks WHO_AM_I (0x0F, expect 0x70), configures CTRL1-4,
reads 12 bytes of accel/gyro, integrates a Madgwick
quaternion, reports Roll/Pitch/Yaw with a CRC-16 payload,
and publishes it over a NimBLE GATT service (UUID 0x1234)
with a Read+Notify characteristic (UUID 0x5678).
Independently rewritten from the MIT reference
`PPTpat/esp32s3-wearable-imu` (C++20, WIP); this instance
is plain C and the on-device state of the reference was
not re-verified.

Verdict. VERIFIED (build only). IMU reads and BLE
notifications were not flashed or observed.

## 44. Round 11 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run
in either instance directory. Flashing and reset are operator
actions under the read-only board rule.

Verdict. INCONCLUSIVE. HUB75 matrix display and LSM6DSOX
attitude/BLE notifications are build-only claims until an
operator flashes and observes each board.

## 45. README completeness and artifacts excluded

Evidence. Each of the two new READMEs has exactly the seven
`##` sections required by `docs/project-context/doc-standard.md`.
Build commands use relative paths; `grep` for `home/lumin/orca`
in the new READMEs found no absolute lane paths. `git status`
after removing local `build/` trees and generated `sdkconfig`
files shows only the new instance files and this decision file.

Verdict. VERIFIED (documentation completeness and repository
hygiene for this commit).

## 46. Round 12 uac2-host

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/uac2-host` succeeded (clean rebuild after
removing the unknown `CONFIG_USB_HOST_ENABLED` symbol). `grep -c
'warning:'` returned 0. `build/uac2_host.bin` is 0x333d0 bytes.
Generated `build/config/sdkconfig.h` shows
`CONFIG_UAC2_HOST_PRIORITY 20` and
`CONFIG_UAC2_ENUM_INTERVAL_MS 1000`. `main/main.c` installs the
generic USB Host Library, registers a client, opens devices and
prints VID/PID, speed, bConfigurationValue and interface
class/subclass, flagging class 0x01 as a UAC candidate.
ESP-IDF 5.5 has no UAC2 audio driver, so no audio endpoint is
claimed and no playback, capture, or feedback-endpoint transfer
is implemented.

Verdict. VERIFIED (build only). Enumeration was not flashed or
observed; audio playback/capture is unimplemented and hardware
behaviour is INCONCLUSIVE.

## 47. Round 12 rgbmeter

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/rgbmeter` succeeded. `grep -c 'warning:'`
returned 0. `build/rgbmeter.bin` is 0x2e030 bytes. Generated
`build/config/sdkconfig.h` shows `CONFIG_RGBMETER_SDA_GPIO 8`,
`CONFIG_RGBMETER_SCL_GPIO 9`, `CONFIG_RGBMETER_IT 5`. The
implementation shares one I2C bus (100000 Hz) between VEML6040
(addr 0x10, registers 0x00/0x01/0x03, RGBW LSB-first 16-bit
pairs at 0x04/0x06/0x08/0x0A) and SSD1306 (addr 0x3C, 128x64
framebuffer bars), and prints measured RGBW plus percentage
differences against `CONFIG_RGBMETER_REF_*` (default 1000).
Independently rewritten from the MIT reference `elutsk/RGBmeter`;
the optional BME68x was not implemented.

Verdict. VERIFIED (build only). Sensor reads and OLED display
were not flashed or observed; VEML6040 module availability was
not confirmed, so hardware behaviour is INCONCLUSIVE.

## 48. Round 12 epaper

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/epaper` succeeded. `grep -c 'warning:'`
returned 0. `build/epaper.bin` is 0x31740 bytes. Generated
`build/config/sdkconfig.h` shows `CONFIG_EPAPER_DC_GPIO 8`,
`CONFIG_EPAPER_BUSY_GPIO 13`, `CONFIG_EPAPER_WIDTH 250`. The
bare-SPI SSD1680 driver resets via RST, sends init commands
0x28 and 0x2F, then writes 0x24 black and 0x26 red frames
(32 bytes/row, 250x122) and refreshes with 0x22/0xFF, polling
BUSY. ESP-IDF 5.5 has no SSD1680 panel driver, so no LVGL is
used. Independently rewritten from the MIT reference
`suleymangunel/ePaperV2`.

Verdict. VERIFIED (build only). Display refresh was not flashed
or observed; Waveshare module availability was not confirmed, so
hardware behaviour is INCONCLUSIVE.

## 49. Round 12 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run
in any instance directory. Flashing and reset are operator
actions under the read-only board rule.

Verdict. INCONCLUSIVE. All three hardware behaviours are
build-only claims until an operator flashes and observes each
board.

## 50. README completeness and artifacts excluded

Evidence. Each of the three new READMEs has exactly the seven
`##` sections required by `docs/project-context/doc-standard.md`.
Build commands use relative paths; `grep` for `home/lumin/orca`
in the new READMEs found no absolute lane paths. `git status`
after removing local `build/` trees and generated `sdkconfig`
files shows only the new instance files and this decision file.

Verdict. VERIFIED (documentation completeness and repository
hygiene for this commit).

## 51. Round 13 dw3000-uwb

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/dw3000-uwb` succeeded after removing two
unused helpers. `grep -c 'warning:'` returned 0.
`build/dw3000_uwb.bin` is 0x315a0 bytes. Generated
`build/config/sdkconfig.h` shows `CONFIG_DW3000_SCK_GPIO 12`.
`main/main.c` resets via RST, reads chip ID register 0x00
(expect 0x3000) with SPI command `0xC0 | reg`, then polls
system-time register 0x01. TWR ranging, pulse configuration,
and distance calculation are not implemented. Independently
rewritten from the MIT reference
`BD8NCF/Skytrack-ESP32S3-UWB-DW3000-DevKit`.

Verdict. VERIFIED (build only). Chip ID and system time were
not flashed or observed; DW3000 module / dedicated board
availability was not confirmed, so hardware behaviour is
INCONCLUSIVE.

## 52. Round 13 jk-bms-can

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/jk-bms-can` succeeded after fixing TWAI
timing-macro initializers with compound literals.
`grep -c 'warning:'` returned 0. `build/jk_bms_can.bin` is
0x2a7d0 bytes. Generated `build/config/sdkconfig.h` shows
`CONFIG_JK_BMS_TX_GPIO 17` and `CONFIG_JK_BMS_BITRATE 500`.
The implementation uses the legacy TWAI driver in listen-only
mode (TX GPIO 17, RX GPIO 18, accept-all filter), logs raw
frames, and decodes 0x0500 (state, voltage, current, SOC) and
0x0501-0x0509 (3 cells per frame, big-endian mV). The full
frame set and temperature frames are not decoded.
Independently rewritten from the MIT reference
`sande5h/jk-bms-can-esp32` (ESP-IDF 6.0) using the ESP-IDF
5.5 legacy TWAI API.

Verdict. VERIFIED (build only). CAN frames were not flashed
or observed; JK BMS availability was not confirmed, so
hardware behaviour is INCONCLUSIVE.

## 53. Round 13 tca9555

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/tca9555` succeeded. `grep -c 'warning:'`
returned 0. `build/tca9555.bin` is 0x2dc30 bytes. Generated
`build/config/sdkconfig.h` shows `CONFIG_TCA9555_ADDR 32`
(0x20). `main/main.c` configures P0/P1 as encoder inputs and
P2 as an LED, polls input port 0 at 20 ms, decodes quadrature
transitions by lookup table, and toggles P2 every 10 ticks.
ESP32-S3 has a RISC-V ULP coprocessor, but ESP-IDF 5.5 has
no ready ULP encoder-decoding library, so polling decoding is
used as the equivalent fallback and the ULP program is not
implemented. Independently rewritten from the MIT reference
`cbaurtx/esp-idf-TCA9555` (IDF 5.1).

Verdict. VERIFIED (build only). Encoder counting and LED
toggling were not flashed or observed; TCA9555 module
availability was not confirmed, so hardware behaviour is
INCONCLUSIVE.

## 54. Round 13 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run
in any instance directory. Flashing and reset are operator
actions under the read-only board rule.

Verdict. INCONCLUSIVE. All three hardware behaviours are
build-only claims until an operator flashes and observes each
board.

## 55. README completeness and artifacts excluded

Evidence. Each of the three new READMEs has exactly the seven
`##` sections required by `docs/project-context/doc-standard.md`.
Build commands use relative paths; `grep` for `home/lumin/orca`
in the new READMEs found no absolute lane paths. `git status`
after removing local `build/` trees and generated `sdkconfig`
files shows only the new instance files and this decision file.

Verdict. VERIFIED (documentation completeness and repository
hygiene for this commit).

## 56. Round 14 ov3660-camera

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/ov3660-camera` succeeded after fixing the
DVP flags initializer. `grep -c 'warning:'` returned 0.
`build/ov3660_camera.bin` is 0x38ca0 bytes. Generated
`build/config/sdkconfig.h` shows `CONFIG_OV3660_HRES 640`
and `CONFIG_OV3660_UART_TX_GPIO 21`. `main/main.c` probes
SCCB at 0x3C (registers 0x3000 expect 0x36, 0x300A expect
0x60), creates an 8-bit DVP controller with `pic_format_jpeg`,
allocates a 640x480 buffer, and controls start/stop and
target FPS via UART1 (TX GPIO 21, RX GPIO 20, 115200 baud).
ESP-IDF 5.5 has no built-in OV3660 sensor driver, so the
JPEG format register table is not written and `fps` only
records the target. Independently rewritten from the
reference `Badhusha8/ov3660_stream` (no LICENSE); no code
was copied.

Verdict. VERIFIED (build only). SCCB probe and frame capture
were not flashed or observed; OV3660 module availability was
not confirmed, so hardware behaviour is INCONCLUSIVE.

## 57. Round 14 documentation deepening

Evidence. `hub75`, `lsm6dsox-ble`, `bno085`, and
`st7735-menu` READMEs were deepened without code changes.
Each still has exactly seven `##` sections per
`docs/project-context/doc-standard.md`; the deepening adds
`###` subsections for key parameters/tuning and
troubleshooting, drawn from the existing `main.c` and
Kconfig defaults (i80 DC levels and PCLK; CTRL1-4,
scales, Madgwick `dt`, BLE advertising interval;
reset sequence and 0x3E read; ST7735 init commands
and polling). `git diff --stat` shows only the four
README files changed for this part.

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the four instances remains INCONCLUSIVE,
as before.

## 58. Round 14 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run
in any instance directory. Flashing and reset are operator
actions under the read-only board rule.

Verdict. INCONCLUSIVE. All hardware behaviours are build-only
or documentation-only claims until an operator flashes and
observes each board.

## 59. README completeness and artifacts excluded

Evidence. The new `ov3660-camera` README and the four
deepened READMEs each have exactly seven `##` sections.
Build commands use relative paths; `grep` for `home/lumin/orca`
in the touched READMEs found no absolute lane paths.
`git status` after removing local `build/` trees and
generated `sdkconfig` files shows only the new instance
files, the four READMEs, and this decision file.

Verdict. VERIFIED (documentation completeness and repository
hygiene for this commit).

## 60. Round 15 bme68x

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/bme68x` succeeded. `grep -c 'warning:'`
returned 0. `build/bme68x.bin` is 0x2dd30 bytes. Generated
`build/config/sdkconfig.h` shows `CONFIG_BME68X_ADDR 119`
(0x77) and `CONFIG_BME68X_SDA_GPIO 8`. `main/main.c` probes
chip ID register 0x60 expecting 0xD1 (BME680) or 0xD3
(BME688), reads the 80-byte calibration block at 0x10-0x5F,
enables humidity (0x75 = 0x01) and measurement (0x74 = 0x13),
then polls status (0x1F) and 12 data bytes at 0x33, decoding
raw pressure/temperature/humidity/gas as little-endian 32-bit
values. The upstream `mauriciobarroso/bme68x_lib` README
contained only a licence and no wiring; address and register
details were checked against Bosch datasheets. Compensation
formulas and gas-resistance conversion are unimplemented.
Independently rewritten; no code was copied.

Verdict. VERIFIED (build only). Chip ID, calibration read and
raw data polling were not flashed or observed; BME68x module
availability was not confirmed, so hardware behaviour is
INCONCLUSIVE.

## 61. Round 15 gray-track-car

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/gray-track-car` succeeded. `grep -c
'warning:'` returned 0. `build/gray_track_car.bin` is
0x2b490 bytes. Generated `build/config/sdkconfig.h` shows
`CONFIG_GRAY_D1_GPIO 13` and `CONFIG_MOTOR_ENA_GPIO 18`.
`main/main.c` uses LEDC low-speed timers 0/1, channels 0/1,
13-bit duty at 1000 Hz; five LM339 comparator inputs D1-D5
(GPIO 13-17, LOW means on the black line) drive a six-state
FSM (STOP, FORWARD, LEFT, RIGHT, LEFT_HARD, RIGHT_HARD) with
duty pairs {0,0}, {4096,4096}, {2048,4096}, {4096,2048},
{1024,4096}, {4096,1024} through an L298P (ENA GPIO 18,
IN1 GPIO 19, IN2 GPIO 20, ENB GPIO 21, IN3 GPIO 8, IN4
GPIO 9, forward direction IN1/IN3 high, IN2/IN4 low).
Polling is 50 ms; HC-SR04 optional ranging and encoder
closed-loop control are unimplemented. Independently
rewritten from the reference `YONG-UNO/EspCar` (MIT);
no code was copied.

Verdict. VERIFIED (build only). Gray-sensor thresholds,
L298P/motor behaviour and tracking were not flashed or
observed; five-gray, L298P and motor availability was not
confirmed, so hardware behaviour is INCONCLUSIVE.

## 62. Round 15 hardware behaviour

Evidence. No `idf.py flash`, `idf.py monitor`, or reset was run
in any instance directory. Flashing and reset are operator
actions under the read-only board rule.

Verdict. INCONCLUSIVE. Both hardware behaviours are build-only
claims until an operator flashes and observes each board.

## 63. README completeness and artifacts excluded

Evidence. Each of the two new READMEs has exactly seven `##`
sections required by `docs/project-context/doc-standard.md`.
Build commands use relative paths; `grep` for `home/lumin/orca`
in the new READMEs found no absolute lane paths. `git status`
after removing local `build/` trees and generated `sdkconfig`
files shows only the new instance files and this decision file.

Verdict. VERIFIED (documentation completeness and repository
hygiene for this commit).

## 64. Round 16 documentation deepening

Evidence. `dw3000-uwb`, `jk-bms-can`, `tca9555`,
`rgbmeter`, `uac2-host`, and `epaper` READMEs were
deepened without code changes. Each still has exactly
seven `##` sections per `docs/project-context/doc-standard.md`;
deepening adds `###` subsections (key parameters/tuning,
pin/device tables, decode/command tables, expected-output
examples, troubleshooting) drawn from the existing
`main.c` and Kconfig defaults (DW3000 reset pulse and
registers 0x00/0x01; JK BMS bitrate fallback and frame
decode table; TCA9555 config 0xFB and encoder 4x4
table; VEML6040 register map and IT formula; USB Host
enumeration steps; SSD1680 command sequence and
FRAME_BYTES 3904). `git diff --stat` shows only the six
README files changed (346 insertions, no code changes).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (13 for dw3000-uwb/jk-bms-can/tca9555, 12 for
rgbmeter/uac2-host/epaper).

## 65. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 66. Round 17 documentation deepening

Evidence. `bme68x`, `gray-track-car`, `ov3660-camera`,
`dht11-ble`, `dht20`, and `pmw3901` READMEs were deepened
without code changes. Each still has exactly seven `##`
sections per `docs/project-context/doc-standard.md`;
deepening adds `###` subsections (key parameters/tuning,
pin/device tables, register/command/decode tables,
expected-output examples, troubleshooting) drawn from the
existing `main.c` and Kconfig defaults (BME68x register
map and SDO address 0x76/0x77; gray-track-car state/duty
table and LEDC timer 0/1; OV3660 SCCB 0x3660, UART
commands and FRAME_BUF_MAX; DHT11 50 us pulse threshold
and GATT UUIDs; DHT20 trigger 0x2C and CRC note;
PMW3901 register map and 0x80 read command). `git diff
--stat` shows only the six README files changed (335
insertions, no code changes).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (15 for bme68x/gray-track-car, 14 for
ov3660-camera, 6 for dht11-ble, 7 for dht20/pmw3901).

## 67. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 68. Round 18 documentation deepening

Evidence. `lora-sx1262` (single shared README at the
parent level, covering sender and receiver), `i2s-test`,
`audio-node`, `wifi-rssi`, `gnss-neo6m`, and `bno085`
READMEs were deepened without code changes. Each still
has exactly seven `##` sections per
`docs/project-context/doc-standard.md`; deepening adds
`###` subsections (key parameters/tuning, pin tables,
command/register/decode tables, expected-output
examples, troubleshooting) drawn from the existing
`main.c`/`sx1262.c` and Kconfig defaults (SX1262
command map, SF7/125 kHz/CR 4/5 and packet params;
I2S 16-bit MSB mono and 256-sample pattern; audio-node
320-byte frame and 30 s WiFi timeout; wifi-rssi
P0=-40 dBm and n clamp 1.5-6.0; GNSS dual-core
tasks and UBX sync; BNO085 register map and
reset sequence). `git diff --stat` shows only the
six README files changed (313 insertions, 13
deletions — bno085 reformat of the existing
`###` blocks).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (9 for lora-sx1262/i2s-test/audio-node, 7 for
wifi-rssi, 10 for gnss-neo6m/bno085).

## 69. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 70. Round 19 documentation deepening

Evidence. `mpu6050`, `ssd1306-oled`, `hub75`,
`lsm6dsox-ble`, `st7735-menu`, and `adc-ntc` READMEs
were deepened without code changes. Each still has
exactly seven `##` sections per
`docs/project-context/doc-standard.md`; deepening adds
`###` subsections (key parameters/tuning, pin/register/
command tables, expected-output examples, troubleshooting)
drawn from the existing `main.c` and Kconfig defaults
(MPU6050 register map, alpha 0.98 and scales 16384/131;
SSD1306 init sequence and control bytes 0x00/0x40;
HUB75 i80 DC/DC levels and PCLK; LSM6DSOX register
map and CRC-16; ST7735 command table including
set_window 0x2E/0x2F; ADC-NTC calibration fallback and
Steinhart-Hart constants). hub75, lsm6dsox-ble and
st7735-menu already had Round 14 `###` blocks; their
existing content was preserved and extended. `git diff
--stat` shows only the six README files changed (330
insertions, 47 deletions — reformat/extension of the
Round 14 blocks).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (6 for mpu6050/ssd1306-oled, 11 for hub75,
11 for lsm6dsox-ble, 10 for st7735-menu, 8 for
adc-ntc).

## 71. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).


## 72. Round 20 documentation deepening

Evidence. `ds3231`, `dma-pwm`, `wifi`, `uart-echo`, `ble`,
and `i2c` READMEs were deepened without code changes. Each
still has exactly seven `##` sections per
`docs/project-context/doc-standard.md`; deepening adds
`###` subsections (key parameters/tuning, pin/register/
command tables, expected-output examples, troubleshooting)
drawn from the existing `main.c` and Kconfig defaults
(DS3231 BCD register map and 1 Hz square wave; DMA-PWM
LEDC 13-bit mapping and ISR notification; wifi retry
semantics and 30 s timeout; uart-echo 20 ms read timeout
and buffer sizes; BLE GATT UUIDs and 500-510 ms
advertising; I2C scan range 0x20-0x7F and 50 ms probe
timeout). `git diff --stat` shows only the six README
files changed (287 insertions, no deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (8 for ds3231/dma-pwm, 4 for wifi/ble, 1 for
uart-echo, 3 for i2c).

## 73. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged.


## 74. Round 21 ld2410c

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/ld2410c` succeeded after adding esp_timer
to PRIV_REQUIRES. `grep -c 'warning:'` returned 0.
`build/ld2410c.bin` is 0x2df70 bytes. Generated
`build/config/sdkconfig.h` shows `CONFIG_LD2410C_TX_GPIO 6`,
`CONFIG_LD2410C_RX_GPIO 5`, `CONFIG_LD2410C_BAUD 115200`,
`CONFIG_LD2410C_HEARTBEAT_MS 5000`. `main/main.c` parses
frames by the `55 FE` tail, validates the `AA FF 04`
header, decodes type 0x00 detection frames (moving/still
distance little-endian cm, energy 0-255), logs state
changes only, and prints a heartbeat every 5 s; type 0x01
gate frames are ignored. Optional SSD1306 display is
disabled by default (`CONFIG_LD2410C_OLED_ENABLED=n`).
Protocol was verified against Hi-Link material
(header AA FF 04, detection byte 3 = 0x00); the
upstream `8enSmith/presence-sensor` (MIT, PlatformIO +
Wokwi simulator) was used as structure reference only;
independently rewritten in ESP-IDF. Module availability
was not confirmed.

Verdict. VERIFIED (build only). UART frame decoding,
state-change logging and heartbeat were not flashed or
observed; LD2410C module availability is unconfirmed, so
hardware behaviour is INCONCLUSIVE.

## 75. Round 21 documentation deepening

Evidence. `blink`, `pwm`, `spi`, `gpio-interrupt`, and
`adc` READMEs were deepened without code changes. Each
still has exactly seven `##` sections per
`docs/project-context/doc-standard.md`; deepening adds
`###` subsections (key parameters/tuning, pin tables,
expected-output examples, troubleshooting) drawn from the
existing `main.c` and Kconfig defaults (blink period
conversion; pwm 13-bit duty and `ledc_update_duty`;
spi 16-byte loopback pattern; gpio-interrupt queue and
`IRAM_ATTR` ISR; adc GPIO 1-only guard and calibration
fallback). `git diff --stat` shows only the five README
files changed for this part.

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the five instances remains INCONCLUSIVE,
as before.

## 76. README completeness and artifacts excluded

Evidence. The new `ld2410c` README and the five deepened
READMEs each have exactly seven `##` sections. Build
commands use relative paths; `grep -c 'home/lumin'` in
each touched README returned 0. `git status` after
removing local `build/` and generated `sdkconfig` shows
only the new instance files, the five READMEs, and this
decision file.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 77. Round 22 ws2812b

Evidence. `source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/ws2812b` succeeded. `grep -c 'warning:'`
returned 0. `build/ws2812b.bin` is 0x30100 bytes. Generated
`build/config/sdkconfig.h` shows `CONFIG_WS2812B_GPIO 38`,
`CONFIG_WS2812B_LED_COUNT 24`, `CONFIG_WS2812B_RESOLUTION_HZ
10000000`. `main/main.c` uses `rmt_new_tx_channel` (GPIO 38,
10 MHz, mem_block_symbols 64, trans_queue_depth 4) and a
simple-encoder callback encoding MSB-first bits ('0' 0.3/0.9 us,
'1' 0.9/0.3 us) in G,R,B order, with a 50 us reset symbol;
frames are drawn every 50 ms with sine-generated rainbow
pixels. Independently rewritten from the MIT reference
`grzegorzwozny/ESP32-WS2812B`; the ESP-IDF 5.5
`led_strip_simple_encoder` example timing was used as an
API reference. LED strip availability was not confirmed.

Verdict. VERIFIED (build only). RMT transmission and
rainbow display were not flashed or observed; WS2812B
strip availability is unconfirmed, so hardware behaviour
is INCONCLUSIVE.

## 78. Round 22 documentation deepening (second pass)

Evidence. `uart-echo`, `i2c`, `spi`, `pwm`, `adc`, and
`blink` READMEs were deepened a second time without code
changes, on top of their Round 21 `###` blocks. Each
still has exactly seven `##` sections per
`docs/project-context/doc-standard.md`; the second pass
adds one further `###` subsection per instance
(frame/boundary semantics drawn from the existing
`main.c`: UART 8N1 format and 1023-byte read limit;
I2C probe semantics and 0x20-0x7F reserved range;
SPI 128-bit simultaneous transfer and queue_size 1;
PWM 13-bit clamp 8191 and `hpoint` 0; ADC calibration
fallback order and single-sample noise; blink
write-then-log ordering and tick rounding).
`git diff --stat` shows only the six README files
changed (74 insertions, no deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before.

## 79. README completeness and artifacts excluded

Evidence. The new `ws2812b` README and the six deepened
READMEs each have exactly seven `##` sections. Build
commands use relative paths; `grep -c 'home/lumin'` in
each touched README returned 0. `git status` after
removing local `build/` and generated `sdkconfig` shows
only the new instance files, the six READMEs, and this
decision file.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 80. Round 23 documentation deepening (second pass)

Evidence. `bme68x`, `gray-track-car`, `ov3660-camera`,
`dht11-ble`, `dht20`, and `pmw3901` READMEs were deepened
a second time without code changes, on top of their
Round 17 `###` blocks. Each still has exactly seven `##`
sections per `docs/project-context/doc-standard.md`;
the second pass adds one further `###` subsection per
instance (data/state/sampling semantics and boundaries
drawn from the existing `main.c`: BME68x 24-bit
`read_u32le` offsets and status handling; gray-track-car
`decide` priority and change-only drive; OV3660
single-buffer and `FRAME_BUF_MAX` limits; DHT11 18 ms
start and checksum failure; DHT20 trigger wait and
unvalidated CRC; PMW3901 per-register read failure and
signed delta). `git diff --stat` shows only the six
README files changed (88 insertions, 5 deletions — the
`## 接线` heading was initially dropped by an edit and
restored in the same pass).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (15 for bme68x/gray-track-car, 14 for
ov3660-camera, 6 for dht11-ble, 7 for dht20/pmw3901).

## 81. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 82. Round 24 documentation deepening (second pass)

Evidence. `lora-sx1262` (single shared parent README
covering sender + receiver), `i2s-test`, `audio-node`,
`wifi-rssi`, `gnss-neo6m`, and `bno085` READMEs were
deepened a second time without code changes, on top of
their Round 18 `###` blocks. Each still has exactly seven
`##` sections per `docs/project-context/doc-standard.md`;
the second pass adds one further `###` subsection per
instance (transmit/receive, self-test, audio-stream,
scan/web, sentence, and read semantics and boundaries
drawn from the existing `main.c`/`sx1262.c`: LoRa
DIO1 timeouts, 32-byte `spi_cmd` limit, receiver
`min(len, 64)` reads and RSSI sign; I2S first-sample-only
match, `i * 257` int16 truncation and uninitialised
`w_buf` tail; audio 320-byte frames, send-before-write
and 30 s WiFi timeout exit; wifi-rssi strongest-RSSI-only
calibration, `MAX_APS` truncation and shared
`ap_list`/`ap_count`; GNSS byte-wise `$` resync and
unused UBX sync constants; BNO085 100-tick timeout and
abort-on-startup-failure). `git diff --stat` shows only
the six README files changed (112 insertions, 0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (9 for lora-sx1262/i2s-test/audio-node, 7 for
wifi-rssi, 10 for gnss-neo6m/bno085).

## 83. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 84. Round 25 documentation deepening (second pass)

Evidence. `mpu6050`, `ssd1306-oled`, `hub75`,
`lsm6dsox-ble`, `st7735-menu`, and `adc-ntc` READMEs
were deepened a second time without code changes, on top
of their Round 19 `###` blocks. Each still has exactly
seven `##` sections per `docs/project-context/doc-standard.md`;
the second pass adds one further `###` subsection per
instance (filter, framebuffer, pattern/handle, attitude/
payload, drawing/button, and conversion semantics and
boundaries drawn from the existing `main.c`: MPU6050
gyro-only calibration, integer `1000 / SAMPLE_HZ`
truncation and skip-on-read-failure; SSD1306 `PAGES`
truncation, ignored command failure and 64-byte
`send_cmds` limit; HUB75 `static` framebuffer, 1-bit
grid and SSD1306-panel-as-generic-i80-handle; LSM6DSOX
gyro-only quaternion integration, `uint8_t` angle
truncation and subscribe-only notify; ST7735 top/bottom
rows only in `draw_border`, DC toggling and falling-edge
button trigger; ADC NTC uncalibrated integer-division
voltage, `11 dB` log wording vs `ADC_ATTEN_DB_12`, and
curve-then-line calibration fallback). `git diff --stat`
shows only the six README files changed (136 insertions,
0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (6 for mpu6050/ssd1306-oled, 11 for hub75/
lsm6dsox-ble, 10 for st7735-menu, 8 for adc-ntc).

## 85. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 86. Round 26 documentation deepening (second pass)

Evidence. `ds3231`, `dma-pwm`, `wifi`, `uart-echo`,
`ble`, and `i2c` READMEs were deepened a second time
without code changes, on top of their Round 20 `###`
blocks. Each still has exactly seven `##` sections per
`docs/project-context/doc-standard.md`; the second pass
adds one further `###` subsection per instance (time/
temperature, conversion/mapping, connection/request,
echo, advertising/characteristic, and scan-loop
semantics and boundaries drawn from the existing
`main.c`: DS3231 `2000 + from_bcd` year, 12-bit sign
extension, 8-byte `reg_write` limit and unused
`REG_HOST_SYNC`; DMA PWM ISR notify, timeout-0 read,
`valid`-only average and 4095 full-scale mapping;
WiFi retry-limit `ip_sem` give waking `app_main`, first
`getaddrinfo` record only, 64-byte `putchar` loop and
hardcoded channel 1; UART echo install order, 2-tick
read timeout and `%s` log on binary data; BLE fixed
`"lane-esp32"` value, `NULL` connect callback and NVS
erase-retry; I2C 96-address loop, probe error skipped
indiscriminately and interval delay after the scan).
`git diff --stat` shows only the six README files changed
(126 insertions, 0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (8 for ds3231/dma-pwm, 4 for wifi/ble, 1 for
uart-echo, 3 for i2c).

## 87. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 88. Round 27 documentation deepening (third pass)

Evidence. `bme68x`, `gray-track-car`, `ov3660-camera`,
`dht11-ble`, `dht20`, and `pmw3901` READMEs were deepened
a third time without code changes, on top of their Round 23
`###` blocks. Each still has exactly seven `##` sections per
`docs/project-context/doc-standard.md`; the third pass adds
one further `###` subsection per instance (startup/sample,
drive/init, control, bit-read, read, and transport
semantics and boundaries drawn from the existing `main.c`:
BME68x abort-on-chip-ID-failure, calibration warn-only and
no-wait enable order; gray-track-car `LEDC_MAX_DUTY` 8192
unused for clamping, fixed forward IN levels and `prev`
initial STOP; OV3660 15-byte UART reads, always-`false`
`on_get_new_trans` return and probe warn-only; DHT11
200 us windows, `uint8_t` checksum wrap and unupdated
`last_value` on failure; DHT20 `NULL`/0-length receive
and discarded CRC bytes; PMW3901 `rx[1]` extraction,
`elapsed_ms` not accumulated on read failure and integer
`1000 / SAMPLE_HZ` delay). `git diff --stat` shows only
the six README files changed (113 insertions, 0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (15 for bme68x/gray-track-car, 14 for
ov3660-camera, 6 for dht11-ble, 7 for dht20/pmw3901).

## 89. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 90. Round 28 documentation deepening (third pass)

Evidence. `lora-sx1262` (single shared parent README
covering sender + receiver), `i2s-test`, `audio-node`,
`wifi-rssi`, `gnss-neo6m`, and `bno085` READMEs were
deepened a third time without code changes, on top of
their Round 24 `###` blocks. Each still has exactly seven
`##` sections per `docs/project-context/doc-standard.md`;
the third pass adds one further `###` subsection per
instance (initialization/task, channel/timeout, task/
event, task/startup, installation/task, and startup-order
semantics and boundaries drawn from the existing
`main.c`/`sx1262.c`: LoRa serial `wait_busy` after every
command, `queue_size` 1, `buf[64]` receiver and
`rx[2]` byte reads; I2S shared `std_cfg` for both
channels, 1000 ms write/read timeouts and uninitialised
`w_buf` tail; audio disconnect handler without retry
count, UDP socket failure returns and unchecked
`inet_pton`; wifi-rssi synchronous scan, AP-only
`wifi_cfg` and ignored `read` return; GNSS install
order, 1-byte reads with 100 ms timeout and log-only
UBX constants; BNO085 bus-then-reset order, startup
abort and 1000 ms timeout). `git diff --stat` shows only
the six README files changed (115 insertions, 0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (9 for lora-sx1262/i2s-test/audio-node, 7 for
wifi-rssi, 10 for gnss-neo6m/bno085).

## 91. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 92. Round 29 documentation deepening (third pass)

Evidence. `mpu6050`, `ssd1306-oled`, `hub75`,
`lsm6dsox-ble`, `st7735-menu`, and `adc-ntc` READMEs
were deepened a third time without code changes, on top
of their Round 25 `###` blocks. Each still has exactly
seven `##` sections per `docs/project-context/doc-standard.md`;
the third pass adds one further `###` subsection per
instance (startup/register, drawing/startup,
initialization/loop, startup/sample, initialization/loop,
and initialization/read semantics and boundaries drawn
from the existing `main.c`: MPU6050 write-then-50 ms
delay, unused `REG_GYRO_XOUT_H`/`REG_TEMP_H` and
integer-division `gyro_offset`; SSD1306 `static const`
init sequence, `y >> 3` byte indexing and integer
diagonal; HUB75 OE-then-bus init, `data_gpios`
`DATA0 + i` generation and `phase` 0–3 cycle;
LSM6DSOX NVS erase-retry, `ESP_ERROR_CHECK` startup
writes and `crc16` bit loop; ST7735 `queue_size` 1,
RST 10 ms pulses and command order; ADC NTC
`11 dB` log wording vs `ADC_ATTEN_DB_12`, curve-then-line
fallback with `*out_handle` written and integer-division
uncalibrated voltage). `git diff --stat` shows only the
six README files changed (118 insertions, 0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (6 for mpu6050/ssd1306-oled, 11 for hub75/
lsm6dsox-ble, 10 for st7735-menu, 8 for adc-ntc).

## 93. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 94. Round 30 documentation deepening (third pass)

Evidence. `ds3231`, `dma-pwm`, `wifi`, `uart-echo`,
`ble`, and `i2c` READMEs were deepened a third time
without code changes, on top of their Round 26 `###`
blocks. Each still has exactly seven `##` sections per
`docs/project-context/doc-standard.md`; the third pass
adds one further `###` subsection per instance (startup/
alarm, initialization/callback, initialization/task,
task/installation, initialization/callback, and startup
semantics and boundaries drawn from the existing
`main.c`: DS3231 bus-then-control/status/alarm/cal
order, `bcd`/`from_bcd` encoding and `0x04` don't-care
bits; DMA PWM LEDC-then-ADC init, `IRAM_ATTR`
`vTaskNotifyGiveFromISR` and `portMAX_DELAY` wait;
WiFi NVS/netif/event-loop init, AP-only `wifi_cfg` and
30 s semaphore return; UART echo single-task creation,
install parameters and `BUF_SIZE - 1` maxlen; BLE NVS
erase-retry, `ble_hs_cfg` registration and `assert(0)`
default; I2C bus-only `app_main` loop with interval
delay after the scan). `git diff --stat` shows only the
six README files changed (117 insertions, 0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (8 for ds3231/dma-pwm, 4 for wifi/ble, 1 for
uart-echo, 3 for i2c).

## 95. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 96. Round 31 fourth-pass documentation deepening

Evidence. `bme68x`, `gray-track-car`, `ov3660-camera`,
`dht11-ble`, `dht20`, and `pmw3901` READMEs were
deepened a fourth time without code changes, on top of
their Round 27 `###` blocks. Each still has exactly seven
`##` sections per `docs/project-context/doc-standard.md`;
the fourth pass adds one further `###` subsection per
instance (bus/config, counting/polling, buffer/config,
startup/advertising, startup/task, and startup/loop
semantics and boundaries drawn from the existing
`main.c`: BME68x `I2C_NUM_0` bus with 7-bit device,
shared 1000 ms timeout and unvalidated chip ID;
gray-track-car integer sums of `bool on_line[5]`,
`mid` priority and unreachable defensive `STATE_STOP`
return; OV3660 initial `running`/`target_fps` state,
`MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA` buffer and
`ctlr_id` 0 / 8-bit / 64-byte DMA config; DHT11-BLE
NVS erase-retry, NimBLE/GATT startup order, advertising
flags/interval and `chr_access` error returns; DHT20
`I2C_NUM_0` bus, zero-initialised `data[6]` and
uninitialised `humidity`/`temp_c` printed only on
`ESP_OK`; PMW3901 `SPI2_HOST` bus, zero-initialised
`rx`, print check before `elapsed_ms` accumulation).
`git diff --stat` shows only the six README files
changed (134 insertions, 0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (15 for bme68x/gray-track-car, 14 for
ov3660-camera, 6 for dht11-ble, 7 for dht20/pmw3901).

## 97. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 98. Round 32 fourth-pass documentation deepening

Evidence. `lora-sx1262`, `i2s-test`, `audio-node`,
`wifi-rssi`, `gnss-neo6m`, and `bno085` READMEs were
deepened a fourth time without code changes, on top of
their Round 28 `###` blocks. Each still has exactly seven
`##` sections per `docs/project-context/doc-standard.md`;
the fourth pass adds one further `###` subsection per
instance (transaction/global, initialization/loop,
initialization/connection, initialization/page, config/
boundary, and config/loop semantics and boundaries drawn
from the existing `main.c`: SX1262 `buf[0] = cmd` splice
with `(n + 1) * 8` length, `spi_cmd_read` ignoring `len`
and `wait_busy` timeout only logging; I2S
`init_duplex` enable order, `r_bytes < 8` not counting
`frames` and `(int16_t)` truncation of `i * 257`;
audio-node NVS/netif/event-loop init, AP-only
`wifi_cfg` and unchecked `inet_pton`; WiFi-RSSI
`elapsed` accumulation by `CALIB_SAMPLE_MS` and
`header[128]`/`off < sizeof(page) - 200` page limits;
GNSS `UART_DATA_8_BITS`/`UART_PARITY_DISABLE` config,
`$`/`idx` handling and static `pps_count`; BNO085
`I2C_NUM_0` bus, `buf[2]` write and zero-initialised
`hub` print). `git diff --stat` shows only the six
README files changed (157 insertions, 0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (9 for lora-sx1262/i2s-test/audio-node, 7 for
wifi-rssi, 10 for gnss-neo6m/bno085).

## 99. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 100. Round 33 new instance ch348

Evidence. New instance `examples/esp32s3/ch348/` was
implemented independently from the `dadaba/esp32_ch348`
(MIT) reference and the ESP-IDF 5.5 USB Host API, reusing
the `uac2-host` enumeration shape but claiming CDC data
interfaces instead of only listing them. `usb_lib_task`
installs the Host (`peripheral_map` BIT0, root port only,
no hub support) and `client_task` opens devices,
fetches the full configuration descriptor with
`usb_host_get_config_desc` (walking `val[]` up to
`wTotalLength`), and claims interfaces of class 0x02
or 0x10 with Bulk IN+OUT endpoints, up to 8 channels.
Each channel allocates 64-byte IN/OUT transfers; the IN
completion callback writes bytes into a 256-byte ring
buffer, echoes them via the OUT endpoint, and resubmits
IN. Two local UART echo tasks (UART1 GPIO 17/16,
UART2 GPIO 18/21, 115200 baud) run in parallel, giving
2 local + 8 USB UART. Build: `source ~/esp/esp-idf/export.sh
&& idf.py build` in `examples/esp32s3/ch348` succeeded
with 0 `warning:` occurrences; `ch348.bin` is 0x3b370
bytes (243 kB). Generated `build/` and `sdkconfig` were
removed before committing. CH348/CH9344 module
availability was not confirmed and no hardware was
flashed, so hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE; USB Hub support explicitly unimplemented,
CDC interface set depends on the module's descriptors.

## 101. Round 33 fourth-pass documentation deepening

Evidence. `mpu6050`, `ssd1306-oled`, `hub75`,
`lsm6dsox-ble`, `st7735-menu`, and `adc-ntc` READMEs
were deepened a fourth time without code changes, on top
of their Round 29 `###` blocks. Each still has exactly
seven `##` sections per `docs/project-context/doc-standard.md`;
the fourth pass adds one further `###` subsection per
instance (bus/conversion, bus/loop, config/handle,
bus/sample, bus/drawing, and config/loop semantics and
boundaries drawn from the existing `main.c`: MPU6050
`I2C_NUM_0` bus, unvalidated WHO_AM_I and
`ACCEL_SCALE`/`GYRO_SCALE` conversion; SSD1306
`buf[64]`/`buf[WIDTH + 1]` first bytes and `blink`
toggle order; HUB75 `LCD_CLK_SRC_DEFAULT`,
`trans_queue_depth` 10 and static `panel` handle;
LSM6DSOX NVS retry, `I2C_NUM_0` bus, `q[4]` initial
state and `0.0174533f` gyro conversion; ST7735
`miso_io_num` -1, `static` row buffer and `== 1`
level checks; ADC-NTC curve/line fitting `chan`
difference and integer-division linear fallback).
`git diff --stat` shows only the six README files
changed (154 insertions, 0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (6 for mpu6050/ssd1306-oled, 11 for
hub75/lsm6dsox-ble, 10 for st7735-menu, 8 for adc-ntc).

## 102. README completeness and artifacts excluded

Evidence. All seven touched READMEs (ch348 plus the
six deepened) each have exactly seven `##` sections in
the order 目的/原理/接线/预期行为/构建/烧录与验证/状态.
Build commands use relative paths; `grep -c 'home/lumin'`
in each touched README returned 0. `git status` shows
only the new `examples/esp32s3/ch348/` tree, the six
modified READMEs, and this decision file; no `build/`
or generated `sdkconfig` files are staged.
`git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 103. Round 34 fourth-pass documentation deepening

Evidence. `ds3231`, `dma-pwm`, `wifi`, `uart-echo`,
`ble`, and `i2c` READMEs were deepened a fourth time
without code changes, on top of their Round 30 `###`
blocks. Each still has exactly seven `##` sections per
`docs/project-context/doc-standard.md`; the fourth pass
adds one further `###` subsection per instance (bus/
conversion, config/sample, config/request, config/loop,
advertising config, and config/probe semantics and
boundaries drawn from the existing `main.c`: DS3231
`buf[8]` write guard, control bit-modification order
and `raw & 0x800` sign extension; DMA PWM
`LEDC_DUTY_BITS` 13, `conv_frame_size` 256 and
`uint64_t` duty intermediate; WiFi static `ip_sem` /
`retry_count`, one-shot `snprintf` request and
`recv_buf[64]` memset-per-read; UART echo macro aliases,
`malloc(BUF_SIZE)` failure path and unchecked
`xTaskCreate`; BLE `{0}`-initialised adv fields,
appearance 0x0200 / LE peripheral role and `NULL`
adv callbacks; I2C `bus_handle` declaration order,
`found` counting and `Scanning ...` print before
`scan_bus`). `git diff --stat` shows only the six
README files changed (156 insertions, 0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (8 for ds3231/dma-pwm, 4 for wifi/ble, 1 for
uart-echo, 3 for i2c).

## 104. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 105. Round 35 new instance pn532-spi

Evidence. New instance `examples/esp32s3/pn532-spi/`
was implemented independently from the
`VictorObaro1/pn532-spi-idf` (MIT) reference: a pure-C
PN532 SPI frame driver (`00 FF FF LEN ~LEN D4 <cmd>
... ~checksum 00` out, `00 FF FF` header with LEN and
checksum validation in), IRQ polled by level (no
interrupt registration), firmware read (0x02) then
SAM configuration (0x14) at startup, and passive
`InListPassiveTarget` (0x4A) polling that prints UID
bytes only when the UID changes. Defaults follow the
brief: SCK GPIO 16, MISO GPIO 2, MOSI GPIO 1, SS
GPIO 14, IRQ GPIO 47, all runtime-configurable via
Kconfig; SPI mode 0 at 1 MHz, poll interval 500 ms.
README documents the DIP/jumper SPI-mode switch and
re-power requirement, the pin table, frame format,
and troubleshooting. Build: `source ~/esp/esp-idf/export.sh
&& idf.py build` in `examples/esp32s3/pn532-spi`
succeeded with 0 `warning:` occurrences; `pn532_spi.bin`
is 0x319e0 bytes (203 kB). Generated `build/` and
`sdkconfig` were removed before committing. PN532
module availability was not confirmed and no hardware
was flashed, so hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE; SPI-mode jumpers, antenna, and card
presence need on-hardware confirmation.

## 106. Round 36 new instance usb-numpad (NKRO base, TinyUSB downgrade)

Evidence. New instance `examples/esp32s3/usb-numpad/`
was implemented independently from the
`Ryuk846/esp32s3-usb-numpad` (MIT) reference. First
checked the local ESP-IDF v5.5.6 tree: `components/usb/`
contains only the USB Host Library (`usb_host.h`,
`usb_types_ch9.h`, `usb_types_stack.h`); no TinyUSB
device stack exists in v5.5.6, while the candidate
requires ESP-IDF v6.0.2. Per the brief, the instance
was downgraded to an NKRO base version and the
toolchain was not upgraded: a pure-C 5x4 GPIO matrix
scan (rows output, columns pulled up, 1 ms per row),
an NKRO 17-bit key bitmap printed to serial, and a
per-key WS2812B LED chain driven by RMT TX at 10 MHz
(pressed keys green, others off). Defaults: rows
GPIO 1-5, cols GPIO 6-8, LED GPIO 38, scan 10 ms,
brightness 64, all Kconfig-configurable. README
documents the downgrade, the pin table, and that no
USB HID endpoint is implemented. Build: `source
~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/usb-numpad` succeeded with 0
`warning:` occurrences; `usb_numpad.bin` is 0x30090
bytes (197 kB). Generated `build/` and `sdkconfig`
were removed before committing. Hardware availability
was not confirmed and no hardware was flashed, so
hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE; USB HID device stack unavailable in
ESP-IDF 5.5.6, so the instance is an NKRO base
version with no USB endpoint.

## 107. Round 37 fifth-pass documentation deepening

Evidence. `bme68x`, `gray-track-car`, `ov3660-camera`,
`dht11-ble`, `dht20`, and `pmw3901` READMEs were
deepened a fifth time without code changes, on top of
their Round 31 `###` blocks. Each still has exactly seven
`##` sections per `docs/project-context/doc-standard.md`;
the fifth pass adds one further `###` subsection per
instance (field/loop, config/state, frame/state,
sample/publish, conversion/loop, and transfer/config
semantics and boundaries drawn from the existing
`main.c`: BME68x `buf[2]` write, `calib[0..7]`-only
print and `||`-chained status/data reads; gray-track-car
`LEDC_LOW_SPEED_MODE` fixed, `state_name` `?` default
and `sensors[5]`/`ins[4]` macro init; OV3660 callbacks
ignoring `handle`/`arg`, `cmd[16]` zero-init and
`volatile int` state; DHT11-BLE `data[5]` zero-init,
`hum=%.1f,temp=%.1f` format and `NULL` mbuf guard;
DHT20 `NULL`/0-length receive, big-endian `h_raw`/`t_raw`
and unclamped conversion; PMW3901 `quadwp`/`quadhd` -1,
`{reg | 0x80, 0x00}` transaction and uninitialised
`motion`/`xl`/`xh`/`yl`/`yh`). `git diff --stat` shows
only the six README files changed (139 insertions,
0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (15 for bme68x/gray-track-car, 14 for
ov3660-camera, 6 for dht11-ble, 7 for dht20/pmw3901).

## 108. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 109. Round 38 fifth-pass documentation deepening

Evidence. `lora-sx1262`, `i2s-test`, `audio-node`,
`wifi-rssi`, `gnss-neo6m`, and `bno085` READMEs were
deepened a fifth time without code changes, on top of
their Round 32 `###` blocks. Each still has exactly seven
`##` sections per `docs/project-context/doc-standard.md`;
the fifth pass adds one further `###` subsection per
instance (task/buffer, config/state, config/frame,
scan/page, config/task, and config/loop semantics and
boundaries drawn from the existing `main.c`: SX1262 sender
`msg[32]`/`hello %d`/`count` 0 and receiver `buf[64]`/`len`,
`SET_RX` `{0x00, 0x00}`, no-timeout DIO1 wait, `irq & 0x10`,
`spi_cmd` `buf[32]` and `(n + 1) * 8`; I2S-test
`I2S_CHANNEL_DEFAULT_CONFIG`, `I2S_STD_CLK_DEFAULT_CONFIG`,
static `tx_chan`/`rx_chan`, uninitialised `w_buf`, zero-init
`r_buf`, `matches`/`frames` 0; audio-node
`wifi_event_handler` ignoring `arg`/`base`, static `ip_sem`,
`WIFI_INIT_CONFIG_DEFAULT()`, `frame[FRAME_BYTES]`
uninitialised, `got` 0; wifi-rssi `scan_config` `{0}`,
`num`/`got`, `path_loss_n` 3.0f, `calibrate` `samples`/
`sum_rssi`/`elapsed` 0, `req[256]` zero-init, `page[4096]`,
`header[128]`; gnss-neo6m `uart_driver_install` RX
`BUF_SIZE * 2`, `line[BUF_SIZE]` zero-init, `idx` 0,
`pps_count` static global, `last` initial `false`; BNO085
`dev_addr_length` `I2C_ADDR_BIT_LEN_7`, `reg_read` `len` 1,
`chip_id`/`page`/`hub` zero-init, `vTaskDelay` with
`CONFIG_BNO085_PRINT_INTERVAL_MS`). `git diff --stat`
shows only the six README files changed (140 insertions,
0 deletions).

Verdict. VERIFIED (documentation completeness). Hardware
behaviour for the six instances remains INCONCLUSIVE,
as before; builds remain VERIFIED from their original
rounds (9 for lora-sx1262/i2s-test/audio-node, 7 for
wifi-rssi, 10 for gnss-neo6m/bno085).

## 110. README completeness and artifacts excluded

Evidence. All six touched READMEs each have exactly
seven `##` sections in the order 目的/原理/接线/预期行为/
构建/烧录与验证/状态. Build commands use relative paths;
`grep -c 'home/lumin'` in each touched README returned 0.
`git diff --name-only` shows only the six README files
(plus this decision file); no `build/` or generated
`sdkconfig` files are staged. `git diff --check` passed.

Verdict. VERIFIED (documentation completeness and
repository hygiene for this commit).

## 111. Round 39 new instance usb-gamepad-servos

Evidence. New instance `examples/esp32s3/usb-gamepad-servos`
was implemented independently (reference candidate
f1andy/esp32s3-usb-gamepad-servos, MIT, consulted only for
the feature shape; no code copied). The implementation uses
the plain ESP-IDF USB Host Library with no registry
components: root-port-only install (`peripheral_map`
BIT(0)), config-descriptor walk to find the first HID
interface (class 0x03) with an interrupt IN endpoint,
`GET_DESCRIPTOR` 0x21 then 0x22 control transfers via
`usb_host_transfer_submit_control`, and a from-scratch HID
short-item report descriptor parser mapping Generic Desktop
axes (X/Y/Z/Rx/Ry/Rz/Slider/Hat) and Button-page fields by
bit offset with Logical Min/Max normalization. First four
axes drive four LEDC servos at 50 Hz / 14-bit duty
(default pins GPIO 4–7, pulse 1000–2000 us); first two
buttons toggle two relay GPIOs (GPIO 17/18) on rising
edges. Build: `source ~/esp/esp-idf/export.sh && idf.py
build` in `examples/esp32s3/usb-gamepad-servos` succeeded
after `idf.py fullclean` with 0 `warning:` occurrences;
`usb-gamepad-servos.bin` is 0x38d20 bytes (232736). README
follows `docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane paths).
Generated `build/` and `sdkconfig` were removed before
committing. No hardware was flashed or observed, so
hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 112. Round 40 new instance iperf3-client

Evidence. New instance `examples/esp32s3/iperf3-client`
was implemented independently (reference candidate
gitarzysta/iperf3-esp32, MIT, consulted only for the
feature shape and protocol summary; no code copied).
ESP-IDF 5.5.6 ships only an iperf 2.x example
(`espressif/iperf-cmd`), so the iperf3 client protocol was
implemented directly: cookie exchange, 4-byte little-endian
protocol version, JSON parameter send, state machine
(4 TEST_STARTED, 3 EXCHANGE_TEST_RESULTS, 5
EXCHANGE_RESULTS, 8 DONE, 7 ERROR), per-stream cookie
association, and `IPERF_DONE` shutdown. TCP forward and
reverse (`-R`) with up to 8 parallel stream tasks; forward
streams share one block buffer (default 128 KiB) to keep
internal heap bounded. Console runs on USB-Serial-JTAG via
`esp_console_new_repl_usb_serial_jtag` with
`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`. Wi-Fi joins from
Kconfig SSID/password. Build: `source ~/esp/esp-idf/
export.sh && idf.py build` in
`examples/esp32s3/iperf3-client` succeeded after
`idf.py fullclean` with 0 `warning:` occurrences;
`iperf3-client.bin` is 0xc2d30 bytes (798000). README
follows `docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane paths).
Generated `build/` and `sdkconfig` were removed before
committing. No hardware was flashed or observed, so
hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 113. Round 41 new instance fido2-key (CTAP frame-processing version)

Evidence. Feasibility check before implementation: local
ESP-IDF v5.5.6 has no USB HID device stack
(`components/usb/` is host-only; `components/esp_hid`
covers BLE/BT/NimBLE device transports only) and no
vendored TinyUSB. The reference candidate
bitandpin/esp-passkey (MIT) depends on the registry
component `espressif/esp_tinyusb ^2.0.1~1`, which is not
vendored locally. Per the brief, the instance was
downgraded to a CTAP base frame-processing version with
no toolchain upgrade and no code copied. Implemented:
CTAPHID 64-byte report parsing, INIT channel negotiation
(16-bit CID in params, BCD 0x0200 response), PING echo,
WRAP dispatch, continuation reassembly with sequence
checking, KEEPALIVE/CANCEL handling, STATUS error codes
(0x01-0x08), a minimal CBOR validity skipper and
`authenticatorGetInfo` CBOR encoder; other CTAP2 commands
return CTAP2_ERR_INVALID_COMMAND (0x11). Console command
`ctaphid <hex>` on USB-Serial-JTAG feeds raw reports; a
boot self-test feeds canned INIT/PING/WRAP frames and
checks responses. Build: `source ~/esp/esp-idf/
export.sh && idf.py build` in
`examples/esp32s3/fido2-key` succeeded after
`idf.py fullclean` with 0 `warning:` occurrences;
`fido2-key.bin` is 0x39aa0 bytes (236192). README
follows `docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane paths)
and states the learning-only, non-certified scope plus
the downgrade. Generated `build/` and `sdkconfig` were
removed before committing. No hardware was flashed or
observed, so hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE. Downgraded to CTAP frame-processing base
version: no USB HID device enumeration, no credential
registration/assertion, no PIN or key storage.

## 114. Round 42 new instance bt-bridge (BLE capture version)

Evidence. Feasibility check before implementation: local
ESP-IDF v5.5.6 has no USB HID device stack
(`components/usb/` is host-only; `esp_hid` device side
covers BLE/BT/NimBLE only) and no vendored TinyUSB. The
reference candidate ScaleDIN/btbridge (MIT) bridges BLE
HID to USB boot-protocol keyboards/mice via a USB device
stack, which is unavailable locally. Per the brief, the
instance was downgraded to a BLE input capture + serial
report version with no toolchain upgrade and no code
copied. Implemented on the NimBLE HOGP host path:
`ble_gap_disc` active scanning with advertisement parsing
for the HID service UUID 0x1812 and Appearance, strongest-
RSSI candidate selection via `esp_hidh_dev_open`, input
reports printed as `usage`/`map`/`id`/`len`/hex lines,
battery events, close handling with rescan. Required
`CONFIG_BT_NIMBLE_HID_SERVICE=y` (gates `nimble_hidh.c`
in `esp_hid`) and `idf.py reconfigure` to apply
`sdkconfig.defaults`. Build: `source ~/esp/esp-idf/
export.sh && idf.py build` in `examples/esp32s3/bt-bridge`
succeeded after `idf.py fullclean` with 0 `warning:`
occurrences; `bt-bridge.bin` is 0x46820 bytes (288800).
README follows `docs/project-context/doc-standard.md`
(seven sections, relative build paths, no absolute lane
paths) and states the downgrade. Generated `build/` and
`sdkconfig` were removed before committing. No hardware
was flashed or observed, so hardware behaviour stays
unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE. Downgraded to BLE input capture + serial
report version: no USB HID device enumeration, no
pairing memory, no boot protocol.

## 115. Round 43 new instance usb-print-server

Evidence. New instance `examples/esp32s3/usb-print-server`
was implemented independently (reference candidate
alex-kish/esp32-s3-usb-print-server, MIT, consulted only
for the feature shape; no code copied). USB Host is
root-port-only (`peripheral_map` BIT(0)); the config
descriptor is walked for the first Printer class (0x07)
interface with a bulk OUT endpoint, the interface is
claimed, and a single OUT transfer (default 16 KiB chunk)
is submitted per TCP chunk with completion serialized by
a binary semaphore (5 s timeout). A TCP listener on
port 9100 forwards each accepted job byte-for-byte to the
printer bulk OUT endpoint, one job at a time; an optional
bulk IN status read runs after each job when
`PRINT_SERVER_STATUS_READ` is set. Wi-Fi joins from
Kconfig SSID/password with up to 5 retries. Build:
`source ~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/usb-print-server` succeeded after
`idf.py fullclean` with 0 `warning:` occurrences;
`usb-print-server.bin` is 0xc4be0 bytes (805856). README
follows `docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane paths).
Generated `build/` and `sdkconfig` were removed before
committing. No hardware was flashed or observed, so
hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 116. Round 44 new instance artnet-dmx

Evidence. New instance `examples/esp32s3/artnet-dmx`
was implemented independently (reference candidate
thomas-engineering/esp_artnet, MIT, requires ESP-IDF
v6.1; consulted only for the feature shape, no code
copied). ESP-IDF v5.5.6 builds it directly, so no
downgrade was needed: UDP listeners on 6454 (Art-Net
OpDmx, universe and length fields parsed) and 5568
(sACN/E1.31, universe at bytes 106-107, length at
123-124) feed one shared 512-channel buffer; a DMX
task emits frames at most every `ARTNET_DMX_REFRESH_MS`
(20 ms) via UART1 at 250 kbaud 8N2, generating BREAK
(180 us) and MAB (40 us) with `uart_set_line_inverse`
(TXD inversion) because the driver has no BREAK API,
then start code 0x00 and 512 channel bytes.
Build: `source ~/esp/esp-idf/export.sh && idf.py
build` in `examples/esp32s3/artnet-dmx` succeeded
after `idf.py fullclean` with 0 `warning:` occurrences;
`artnet-dmx.bin` is 0xbcbc0 bytes (773056). README
follows `docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane paths).
Generated `build/` and `sdkconfig` were removed before
committing. No hardware was flashed or observed, so
hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 117. Round 45 new instance obd-kline

Evidence. New instance `examples/esp32s3/obd-kline`
was implemented independently (reference candidate
erdemerciyas/K-line-Ecu, MIT, consulted only for the
feature shape; no code copied; no round display or
L9637D binding). UART1 at 10400 baud 8N1 speaks
ISO 14230-4 KWP2000 frames (format 0x68, length byte
len|0xF0, XOR checksum). Fast init pulses the line
low/high 25 ms via `uart_set_line_inverse`, then
StartCommunication (PID 0x81, data 0x00). Slow init
bit-bangs the 5-baud address 0x33 on the TX pin at
200 ms per bit (LSB first), restores the UART pin,
waits for 0x55 sync, reads two keywords, sends the
complement 0xCC, then StartCommunication. Console
commands `init`, `pid` (mode 01 decoders for RPM,
speed, coolant, MAF, throttle, load, MAP, O2),
`dtc` (mode 03, P/C/B/U decode), and `live` polling
run on USB-Serial-JTAG. Build: `source ~/esp/esp-idf/
export.sh && idf.py build` in
`examples/esp32s3/obd-kline` succeeded after
`idf.py fullclean` with 0 `warning:` occurrences;
`obd-kline.bin` is 0x3f1f0 bytes (258544). README
follows `docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane paths).
Generated `build/` and `sdkconfig` were removed before
committing. No hardware was flashed or observed, so
hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 118. Round 46 new instance uprint

Evidence. New instance `examples/esp32s3/uprint` (Basic
variant, >=4 MB flash) was implemented independently
(reference candidate dmyrenne/uprint, MIT; GitHub API
rate-limited during research, so the implementation
follows the brief's feature shape and the local `ch348`
CDC pattern; no code copied). microSD mounts as FAT
at `/sdcard` via SDMMC 4-bit at 20 MHz. USB Host is
root-port-only; the config descriptor is walked for a
CDC data interface (class 0x02 or 0x10) with bulk IN
and bulk OUT endpoints, claimed with 64-byte transfers.
A print task sends G-code lines one at a time, waiting
for a bulk IN `ok` ack (configurable timeout), skips
comments and empty lines, and emits `M73 P<n>` every
`UPRINT_M73_INTERVAL` percent. Console commands
`list`, `start`, `pause`, `resume`, `cancel`, `status`
run on USB-Serial-JTAG. Build: `source ~/esp/esp-idf/
export.sh && idf.py build` in `examples/esp32s3/uprint`
succeeded after `idf.py fullclean` with 0 `warning:`
occurrences; `uprint.bin` is 0x58510 bytes (361744).
README follows `docs/project-context/doc-standard.md`
(seven sections, relative build paths, no absolute lane
paths). Generated `build/` and `sdkconfig` were removed
before committing. No hardware was flashed or observed,
so hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 119. Round 47 new instance usb-bms-can

Evidence. New instance `examples/esp32s3/usb-bms-can`
was implemented independently (reference candidate
ruppertcaio/esp32s3-usb-host-bms-reader, MIT, consulted
for the feature shape and frame layout; no code copied;
generic USB-serial, no EVPV binding). USB Host is
root-port-only; the config descriptor is walked for a
CDC data interface (class 0x02 or 0x10) with a bulk IN
endpoint, claimed with 64-byte transfers; callbacks
assemble newline-terminated CSV lines
(`pack_voltage,current,min_cell,max_cell`) into shared
state. The MCP2515 driver is bare SPI: reset, config-
mode check, CNF1-3 for 500 kbit/s from
`USB_BMS_OSC_HZ` (8 or 16 MHz), normal mode, then
LOAD_TX0 + RTS_TX0 standard frame 0x300, DLC 8, every
250 ms while data is fresh (3 s). Frame layout: pack
voltage 0.01 V LE, current int16 0.1 A LE, cell delta
mV LE, alert bit at byte 6 bit 0 (low pack voltage or
delta threshold). Build: `source ~/esp/esp-idf/
export.sh && idf.py build` in
`examples/esp32s3/usb-bms-can` succeeded after
`idf.py fullclean` with 0 `warning:` occurrences;
`usb-bms-can.bin` is 0x3f520 bytes (259360). README
follows `docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane paths).
Generated `build/` and `sdkconfig` were removed before
committing. No hardware was flashed or observed, so
hardware behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 120. Round 48 new instance mi-remote

Evidence. New instance `examples/esp32s3/mi-remote`
was implemented independently (reference candidate
ncmro7/MI-RC003-ESP32-Bridge, MIT, consulted for the
feature shape; no code copied). Feasibility check:
the reference depends on `espressif/esp_tinyusb`
(USB HID/UAC device stack), which is unavailable in
local ESP-IDF v5.5.6 (`components/usb/` is host-only
and `esp_hid` covers BLE/BT/NimBLE transports), so
the instance is downgraded to BLE HID capture plus
serial report, following the proven `bt-bridge`
NimBLE HOGP host pattern. NimBLE starts via
`nimble_port_freertos_init`; active scanning with
`ble_gap_disc` parses advertisements for the 0x1812
HID service or non-zero Appearance, keeping up to
`MI_REMOTE_MAX_DEVICES` candidates with name and
RSSI. After `BLE_GAP_EVENT_DISC_COMPLETE`, candidates
matching `MI_REMOTE_NAME_FILTER` (default `MI RC`)
are preferred, then strongest RSSI, connected via
`esp_hidh_dev_open`. Input reports print as
`input usage=... map=... id=... len=... data=<hex>`;
8-byte keyboard reports (modifier + 6 key slots)
decode to `keys:` lines only on change, using a
key-name table; battery events print percent;
disconnect frees the device and rescans after
`MI_REMOTE_RESCAN_DELAY_S`. Build: `source
~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/mi-remote` succeeded after
`idf.py fullclean` with 0 `warning:` occurrences;
`mi-remote.bin` is 0x46c40 bytes (289856). README
follows `docs/project-context/doc-standard.md`
(seven sections, relative build paths, no absolute
lane paths). Generated `build/` and `sdkconfig`
were removed before committing. No hardware was
flashed or observed, so hardware behaviour stays
unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 121. Round 49 new instance bittorrent-tracker

Evidence. New instance
`examples/esp32s3/bittorrent-tracker` was
implemented independently (reference candidate
prefuld00/esp32-s3-bittorrent-tracker, MIT,
consulted for the feature shape; no code copied).
Pure software, no peripherals. WiFi STA join
starts two lwIP TCP servers: announce on port
6969 and an HTML dashboard on port 80, plus a
30-second expiry task. Announce handling reads
the request, percent-decodes `info_hash` and
`peer_id` (20 bytes each), `port`, `uploaded`,
`downloaded`, `left`, `compact`, `event`, `ip`
(falling back to the client source address);
malformed requests get a bencode `failure
reason` (HTTP 400). The peer database is a
mutex-protected in-memory table of up to
`BT_TRACKER_MAX_TORRENTS` torrents and
`BT_TRACKER_MAX_PEERS` peers each, keyed by
info_hash then peer_id; `event=stopped` removes
the peer; peers unseen for `BT_TRACKER_PEER_TTL_S`
are expired. Responses are bencode dictionaries
with sorted keys (`complete`, `incomplete`,
`interval`, `peers`); `compact=1` returns
6-byte binary peer entries (IP + big-endian
port), otherwise a list of `ip` / `peer id` /
`port` dictionaries, excluding the requester.
The dashboard lists torrents (seeders, leechers)
and peers (address, port, left, transfer
counters, age). HTTP-only (no UDP tracker), so
the instance is a LAN test tracker. Build:
`source ~/esp/esp-idf/export.sh && idf.py build`
in `examples/esp32s3/bittorrent-tracker`
succeeded after `idf.py fullclean` with 0
`warning:` occurrences; `bittorrent-tracker.bin`
is 0xb8ff0 bytes (758528). README follows
`docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane
paths). Generated `build/` and `sdkconfig` were
removed before committing. No hardware was
flashed or observed, so hardware behaviour
stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 122. Round 49 new instance uart-ota

Evidence. New instance `examples/esp32s3/uart-ota`
was implemented independently (reference
candidate ADCDS/uart-ota, MIT, consulted for the
feature shape; no code copied). UART1 (TX GPIO
17, RX GPIO 16, 115200 8N1, all configurable)
is read continuously by `uart_rx_task` and pushed
into a sequence-numbered ring buffer allocated
from PSRAM (`UART_OTA_BUFFER_KB`, default 256
KiB) with an internal-RAM fallback. A TCP server
on `UART_OTA_TCP_PORT` (default 23) accepts a
single client at a time; `sender_task` replays
the backlog oldest-first on connect and then
streams live bytes, using a connection
generation counter to notice disconnects; a
per-connection `tcp_to_uart_task` forwards
client bytes back to UART and owns cleanup.
Host-side use is via `socat` PTY plus `picocom`
or plain `nc`. The README states the design has
no authentication or encryption and is for
isolated bench use only. Build: `source
~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/uart-ota` succeeded after
`idf.py fullclean` with 0 `warning:` occurrences;
`uart-ota.bin` is 0xbeb10 bytes (781056). README
follows `docs/project-context/doc-standard.md`
(seven sections, relative build paths, no
absolute lane paths). Generated `build/` and
`sdkconfig` were removed before committing. No
hardware was flashed or observed, so hardware
behaviour stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 123. Round 50 new instance wifi-observatory

Evidence. New instance
`examples/esp32s3/wifi-observatory` was
implemented independently (reference candidate
maggogerka/esp32-wifi-observatory, MIT,
consulted for the feature shape; no code copied).
Pure software, no peripherals. The device runs
as a WiFi AP (optional STA join when
`OBS_STA_SSID` is set). A scan task starts
non-blocking scans with `esp_wifi_scan_start`
and waits for `WIFI_EVENT_SCAN_DONE` (15 s
timeout) before reading results, so the
mutex-guarded snapshot only ever holds complete
scans; it carries a generation counter, a
timestamp, and up to `OBS_MAX_APS` AP records.
A raw-socket HTTP server on port 80 serves an
embedded dashboard (HTML/JS polling every 2 s)
and a versioned JSON API: `/api/v1/scan`
(generation, timestamp, AP list with SSID,
BSSID, channel, RSSI, auth name) and
`/api/v1/status` (uptime, scan interval,
generation, counts, STA state); unknown paths
return 404. SSID backslashes and quotes are
escaped in JSON. Build: `source
~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/wifi-observatory` succeeded
after `idf.py fullclean` with 0 `warning:`
occurrences; `wifi-observatory.bin` is 0xb9130
bytes (758064). README follows
`docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane
paths). Generated `build/` and `sdkconfig` were
removed before committing. No hardware was
flashed or observed, so hardware behaviour
stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 124. Round 50 new instance sim7670g-ppp

Evidence. New instance
`examples/esp32s3/sim7670g-ppp` was implemented
independently (reference candidate
rashidvali/waveshare-esp32-s3-sim7670g-ppp, MIT,
consulted for the feature shape; no code copied;
generic UART pins, no vendor board binding). The
ESP-IDF 5.5.6 tree has no `esp_modem` component,
so the instance uses lwIP's in-tree PPPoS behind
`CONFIG_LWIP_PPP_SUPPORT`. UART1 (TX GPIO 17,
RX GPIO 16, 115200 8N1, all configurable) runs
an AT state machine: `at_send` collects response
lines until OK/CONNECT/ERROR/timeout. The init
sequence is `AT`, `ATE0`, `AT+CMEE=1`,
`AT+CGDCONT=1,"IP","<APN>"`, `AT+CSQ`,
`AT+COPS?`, `AT+CGATT=1` (retried up to 3
times), then `ATD<SIM7670G_DIAL_STRING>` with a
10 s minimum timeout. After CONNECT, a UART RX
task feeds `pppos_input_tcpip`; the PPPoS output
callback writes PPP bytes back to UART; PAP auth
is set when a user is configured; the link
status callback logs the assigned IPv4 address
and triggers a redial after 5 s on link down.
An optional PWRKEY pulse is supported when
`SIM7670G_PWRKEY_GPIO` >= 0. Build: `source
~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/sim7670g-ppp` succeeded after
`idf.py fullclean` with 0 `warning:` occurrences;
`sim7670g-ppp.bin` is 0x57880 bytes (359296).
README follows `docs/project-context/doc-standard.md`
(seven sections, relative build paths, no
absolute lane paths) and documents the AT
initialization sequence and dial parameters.
Generated `build/` and `sdkconfig` were removed
before committing. No hardware was flashed or
observed, so hardware behaviour stays
unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 125. Round 51 new instance audio-spectrum

Evidence. New instance
`examples/esp32s3/audio-spectrum` was
implemented independently (reference candidate
clutchitggs/xiao-edge-audio, MIT, consulted for
the feature shape; no code copied). Pipeline:
PDM microphone at 16 kHz through I2S PDM RX in
PDM-to-PCM mode (ESP32-S3, I2S_NUM_AUTO,
16-bit mono, generic CLK/DIN pins), Hann window,
then a self-contained iterative radix-2 FFT.
Feasibility check: `esp-dsp` is absent from the
local ESP-IDF 5.5.6 tree (no component, no
headers, no `dsps_fft2r` symbols), so the
instance ships its own in-place Cooley-Tukey
FFT with bit-reversed input and per-stage
twiddles; the README states this fallback
explicitly. Magnitudes are converted to dB with
a -120 dB floor and published as a
mutex-guarded frame (generation, timestamp,
FFT_MAX/2 bins, so FFT sizes up to 4096 report
all bins). The WebSocket server is hand-rolled
over raw lwIP sockets on port 80: SHA-1 via
mbedtls and a base64 Sec-WebSocket-Accept for
the handshake, unmasked server text frames with
126/127 length forms, one client at a time
guarded by an atomic flag, each client pushed
from its own task so the listener keeps serving
HTTP. The embedded dashboard draws a canvas
spectrum chart from JSON frames. Build: `source
~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/audio-spectrum` succeeded
after `idf.py fullclean` with 0 `warning:`
occurrences; `audio-spectrum.bin` is 0xbd730
bytes (775920). README follows
`docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane
paths). Generated `build/` and `sdkconfig` were
removed before committing. No hardware was
flashed or observed, so hardware behaviour
stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 126. Round 51 new instance usb-kbd-monitor

Evidence. New instance
`examples/esp32s3/usb-kbd-monitor` was
implemented independently (reference candidate
Svarkovsky/esp32-usb-kbd-monitor, MIT,
consulted for the feature shape; no code
copied). USB Host is root-port-only (no hub
support); the async state machine follows the
lane's proven `usb-gamepad-servos` shape:
ST_IDLE -> ST_GET_HID_DESC -> ST_GET_REPORT_DESC
-> ST_STREAMING, with control transfers for the
HID descriptor (report descriptor length only,
no full descriptor parser) and an interrupt IN
transfer for streaming. Reports are decoded as
the 8-byte HID boot protocol: byte 0 modifier
bitmask (LCTRL, LSHIFT, LALT, LGUI, RCTRL,
RSHIFT, RALT, RGUI), byte 1 reserved, bytes 2-7
key slots; Usage Page 0x07 codes 0x01-0x63 are
mapped to names through a lookup table, unknown
codes print as hex. Only changes in the modifier
byte or key slots print (reserved byte ignored),
so key-repeat spam is suppressed; each change
logs `keys: ...` with modifiers joined by `+`
and, when `KBD_MONITOR_LOG_RAW` is set, the raw
8 bytes in hex. Build: `source
~/esp/esp-idf/export.sh && idf.py build` in
`examples/esp32s3/usb-kbd-monitor` succeeded
after `idf.py fullclean` with 0 `warning:`
occurrences; `usb-kbd-monitor.bin` is 0x38790
bytes (231312). README follows
`docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane
paths). Generated `build/` and `sdkconfig` were
removed before committing. No hardware was
flashed or observed, so hardware behaviour
stays unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 127. Round 52 new instance max31856

Evidence. New instance `examples/esp32s3/max31856`
was implemented independently (reference candidate
HwzLoveDz/MAX31856_ESP-IDF_Thermocouple, MIT,
consulted for the feature shape; no code copied;
generic SPI pins, no vendor board binding). SPI2
bus at mode 0 with the configured SCK/MOSI/MISO/CS
pins; register access uses one polling transfer
with the command byte prepended (read `0x80 |
(reg << 1)`, write `reg << 1`). On boot CR0 is
written with fault detection on, auto-convert, the
configured thermocouple type (K/J/T/N/S/E/B/R via
a lookup table), and the 50/60 Hz filter. Each
poll reads the thermocouple register (0.25 °C
steps, sign-extended from bit 13), the internal
cold-junction register (0.0625 °C steps,
sign-extended from bit 11), and the fault status
register; the poll loop logs both temperatures and
`fault=0x%02X`, naming each set fault bit (open,
short to VDD/GND, over/under-range, TJC, TCG,
bias) and the low-byte fault bit separately. Build:
`source ~/esp/esp-idf/export.sh && idf.py build`
in `examples/esp32s3/max31856` succeeded after
`idf.py fullclean` with 0 `warning:` occurrences;
`max31856.bin` is 0x313e0 bytes (201696). README
follows `docs/project-context/doc-standard.md`
(seven sections, relative build paths, no absolute
lane paths). Generated `build/` and `sdkconfig`
were removed before committing. No hardware was
flashed or observed, so hardware behaviour stays
unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 128. Round 53 new instance tmag3001

Evidence. New instance `examples/esp32s3/tmag3001`
was implemented independently (reference candidate
WilliTourt/Orbi-SpaceMouse, MIT, consulted for the
feature shape; no code copied; single sensor only,
no 6DOF solver). I2C master at 400 kHz (configurable
100-400 kHz) with 7-bit address 0x03 or 0x04.
Register access uses `i2c_master_transmit` for
writes and `i2c_master_transmit_receive` for
repeated-start reads. Init writes a software reset
(0x00 = 0x80), enables the temperature sensor
(0x00 = 0x40), then writes the measurement
configuration (averaging and data-rate bits from
Kconfig, continuous mode 0x03). Each poll waits
for the data-ready bit in the status register
(0x0A, 200 ms timeout, 5 ms checks), reads X/Y/Z
and temperature blocks (0x02/0x04/0x06/0x08),
and clears the ready flag by re-reading status.
Scale: magnetic field raw * 0.0625 mT/count,
temperature raw * 0.0625 °C. The poll loop logs
converted values, raw counts, heading
(atan2(y, x) normalized to [0, 360)), magnitude,
and temperature, and warns on the saturation bit.
Build: `source ~/esp/esp-idf/export.sh && idf.py
build` in `examples/esp32s3/tmag3001` succeeded
after `idf.py fullclean` with 0 `warning:`
occurrences; `tmag3001.bin` is 0x2e1a0 bytes
(189312). README follows
`docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane
paths). Generated `build/` and `sdkconfig` were
removed before committing. No hardware was
flashed or observed, so hardware behaviour stays
unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 129. Round 54 new instance ax25-decode

Evidence. New instance `examples/esp32s3/ax25-decode`
was implemented independently (reference candidate
s1lviu/aiocgate, MIT, consulted for the feature
shape; no code copied; serial input only, no AIOC
or radio binding). UART1 at 1200 baud feeds a
byte-at-a-time KISS parser (WAIT_FEND / IN_FRAME /
ESCAPE states, 512-byte frame buffer, FEND 0xC0,
escape 0xDB 0xDC/0xDD). Data frames (command 0x00)
are decoded as AX.25: destination and source
callsigns (7 bytes each, ASCII shifted left one
bit, SSID from bits 4:1, extension flag bit 0),
digipeaters until the terminating flag, control
and PID bytes, then the info payload. Only UI
frames (control 0x03, PID 0xF0) are logged and
forwarded; the reconstructed line
`SRC>DST,digi...:payload` is sent to APRS-IS over
a persistent TCP connection (default
`rotate.aprs.net:14580`) after a `user ... pass
...` login using the standard six-character
passcode hash (or the configured override), with
5 s reconnect backoff. Wi-Fi is STA with retry;
the UART task and APRS task run independently.
Build: `source ~/esp/esp-idf/export.sh && idf.py
build` in `examples/esp32s3/ax25-decode` succeeded
after `idf.py fullclean` with 0 `warning:`
occurrences; `ax25-decode.bin` is 0xbf520 bytes
(783600). README follows
`docs/project-context/doc-standard.md` (seven
sections, relative build paths, no absolute lane
paths). Generated `build/` and `sdkconfig` were
removed before committing. No hardware was
flashed or observed, so hardware behaviour stays
unobserved.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 130. Round 55 new instance motor-monitor

New instance `examples/esp32s3/motor-monitor` (DC motor
vibration monitor): ADXL345 SPI mode 3 (read `0x80 | reg`,
write `reg`, DEVID 0xE5 checked at 0x00), DATA_FORMAT
`0x08 | range_code`, BW_RATE 0x0C (400 Hz), POWER_CTL 0x08;
10-bit samples decoded with `>> 6` and scaled by
`range_g / 512.0f`. A self-contained iterative radix-2 FFT
(256 points at 400 Hz, Hann window, mean removed) finds the
bin nearest rpm/60 Hz per axis and reports the vector
magnitude in g as the 1x component. A TCRT5000 GPIO
falling-edge tach counts blade passes; RPM is computed over
a 1-second `esp_timer` window. The 1x component is compared
against the `MOTOR_BASELINE_G` healthy baseline (milli-g,
default 100 = 0.100 g) and flagged `IMBALANCE` above it.
Implementation delegated to a `pstack:poteto-agent`
subagent under the Feature playbook; parent reviewed the
diff, ran deslop (four unreachable Kconfig-range guards
removed, behavior unchanged), and rebuilt independently.
Build: `source ~/esp/esp-idf/export.sh && idf.py fullclean
&& idf.py build` in `examples/esp32s3/motor-monitor`
succeeded with 0 `warning:` occurrences; `motor-monitor.bin`
is 0x34530 bytes (214320). README follows
`docs/project-context/doc-standard.md` (seven sections,
relative build paths, no absolute lane paths). Generated
`build/` and `sdkconfig` were removed before committing.
No hardware was flashed or observed, so hardware behaviour
stays unobserved.

Evidence. Build exit 0 with 0 warnings; `motor-monitor.bin`
0x34530 bytes. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 131. Round 56 new instance cinema-3d

New instance `examples/esp32s3/cinema-3d` (real-time 3D
landscape rendering): ILI9341 320x240 driven over bare SPI
mode 0 with a DC GPIO, following the `st7735-menu` write
path (SWRESET 0x01, SLPOUT 0x11, pixel format 0x3A = 0x55,
MADCTL 0x36 = 0x48, DISPON 0x29). Rendering is a
column-scanline pseudo-3D heightfield: each column marches
a ray from the camera, projects the nearest terrain hit
with `row = horizon + (cam_h - h) * focal / d`, paints a
sky gradient above the surface row and distance-shaded
terrain below, with a sun disc near a fixed azimuth.
Two tasks pinned to cores 0 and 1 render 120-row strips
into private framebuffers and flush under one SPI mutex;
the camera state has a single writer (top task) under a
separate mutex. Implementation delegated to a
`pstack:poteto-agent` subagent under the Feature playbook;
parent reviewed the diff, ran deslop (no slop found), and
rebuilt independently. Build: `source ~/esp/esp-idf/export.sh
&& idf.py fullclean && idf.py build` in
`examples/esp32s3/cinema-3d` succeeded with 0 `warning:`
occurrences; `cinema-3d.bin` is 0x329c0 bytes (207296).
README follows `docs/project-context/doc-standard.md`
(seven sections, relative build paths, no absolute lane
paths). Generated `build/` and `sdkconfig` were removed
before committing. No hardware was flashed or observed, so
hardware behaviour stays unobserved.

Evidence. Build exit 0 with 0 warnings; `cinema-3d.bin`
0x329c0 bytes. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 132. Round 57 new instance elv1-decode

New instance `examples/esp32s3/elv1-decode` (ELV1 smart-meter
telegram decoder core): UART1 input (TX GPIO 17, RX GPIO 16,
9600 baud), a byte-wise parser state machine (WAIT_START,
LENGTH, TRANSPORT, START_BYTE, BODY, END_BYTE, CRC, END_SEQ)
for SML frames (4 x 0x1B start, little-endian length,
transport divisor 0x01 0x01, start byte 0x76, end byte 0x0A,
4 x 0x1B end), CRC-16/CCITT (poly 0x1021, init 0x0000,
non-reflected) over the start sequence through the end byte,
and TLV decoding of get_list_response value lists into OBIS
registers with scaler/unit conversion. A boot self-test feeds
a synthetic frame through the parser and logs PASS/FAIL.
Upstream verification by the parent: no ELV1-specific
permissively licensed source exists (GitHub search hits were
unrelated); the frame shape was grounded in pysml (MPL-2.0)
and goSML (Apache-2.0). The protocol core is an independent
first-principles implementation; the ELV1 evaluation stays
INCONCLUSIVE. Implementation delegated to a
`pstack:poteto-agent` subagent under the Feature playbook;
parent reviewed the diff, ran deslop (two unreachable guards
removed, behaviour unchanged), and rebuilt independently.
Build: `source ~/esp/esp-idf/export.sh && idf.py fullclean
&& idf.py build` in `examples/esp32s3/elv1-decode`
succeeded with 0 `warning:` occurrences; `elv1-decode.bin`
is 0x323f0 bytes (205776). README follows
`docs/project-context/doc-standard.md` (seven sections,
relative build paths, no absolute lane paths). Generated
`build/` and `sdkconfig` were removed before committing.
No hardware was flashed or observed, so hardware behaviour
stays unobserved.

Evidence. Build exit 0 with 0 warnings; `elv1-decode.bin`
0x323f0 bytes. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE. ELV1 protocol evaluation INCONCLUSIVE.

## 133. Round 58 new instance wifi-nat-dns

New instance `examples/esp32s3/wifi-nat-dns` (Wi-Fi NAT +
DNS relay subset): APSTA mode with the STA joining an
upstream 2.4 GHz network and an AP serving a local subnet
(192.168.4.1/24, DHCP server on the AP netif). A DNS relay
task binds UDP :53, forwards each query over a short-lived
socket to the upstream resolver (auto-detected via
`esp_netif_get_dns_info`, or the `NAT_DNS_UPSTREAM` IPv4
override), and relays the response back; one query at a
time with a `NAT_DNS_TIMEOUT_MS` wait. STA reconnect uses a
one-shot `esp_timer` (2 s) instead of blocking the event
handler, and disconnect clears upstream-DNS validity. NAT
itself is unavailable in ESP-IDF v5.5.6 (no `lwip_nat`, no
`esp_netif` NAT API), so this cut is AP + DHCP + DNS relay
only, with no Tailscale userspace. Upstream
Csontikka/esp32-tailscale-subnet-router verified MIT
(pushed 2026-12-28) by the parent; implementation is an
independent rewrite. Implementation delegated to a
`pstack:poteto-agent` subagent under the Feature playbook;
parent reviewed the diff, ran deslop (no slop found), and
rebuilt independently. Build: `source ~/esp/esp-idf/export.sh
&& idf.py fullclean && idf.py build` in
`examples/esp32s3/wifi-nat-dns` succeeded with 0 `warning:`
occurrences; `wifi-nat-dns.bin` is 0xbbc70 bytes (769136).
README follows `docs/project-context/doc-standard.md`
(seven sections, relative build paths, no absolute lane
paths). Generated `build/` and `sdkconfig` were removed
before committing. No hardware was flashed or observed, so
hardware behaviour stays unobserved.

Evidence. Build exit 0 with 0 warnings; `wifi-nat-dns.bin`
0xbbc70 bytes. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 134. Round 59 new instance ghostlight-node

New instance `examples/esp32s3/ghostlight-node` (ghostlight
node core): W5500 Ethernet via the in-tree `esp_eth` SPI
MAC/PHY (`esp_eth_mac_new_w5500`, `esp_eth_phy_new_w5500`,
netif glue via `ESP_NETIF_DEFAULT_ETH()`), and dual RS485
half-duplex ports (UART1/UART2, `UART_MODE_RS485_HALF_DUPLEX`)
that poll, count, and echo received bursts back on the same
port. A heartbeat task logs link state, IP, per-port rx/tx
counters, and uptime. Upstream
DefeatedWarrior/ghostlight-node-firmware verified MIT
(pushed 2026-12-01) by the parent; implementation is an
independent rewrite. Scope is the driver core + RS485 +
serial report only; no Art-Net/sACN application layer in
this cut. Implementation delegated to a
`pstack:poteto-agent` subagent under the Feature playbook;
parent reviewed the diff, ran deslop (no slop found), and
rebuilt independently. Build: `source ~/esp/esp-idf/export.sh
&& idf.py fullclean && idf.py build` in
`examples/esp32s3/ghostlight-node` succeeded with 0
`warning:` occurrences; `ghostlight-node.bin` is 0x65dc0
bytes (417216). README follows
`docs/project-context/doc-standard.md` (seven sections,
relative build paths, no absolute lane paths). Generated
`build/` and `sdkconfig` were removed before committing.
No hardware was flashed or observed, so hardware behaviour
stays unobserved.

Evidence. Build exit 0 with 0 warnings; `ghostlight-node.bin`
0x65dc0 bytes. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 135. Round 60 upgrade of instance uac2-host

Upgraded the existing `examples/esp32s3/uac2-host`
instance (Round 12, enumeration only) to the ESP-IDF
v5.5.6-achievable UAC2 subset: USB host enumeration kept,
plus a descriptor parser walking the full config
descriptor (Audio Control subtypes: header, input/output
terminals, mixer/selector/feature/processing/extension
units, clock selector/source/valid-source units; Audio
Streaming subtypes: interface header, Type I/II/III
formats with preferred sample rate, AS endpoint
attributes), a clock-topology table with terminal-link
resolution, and a stream start/stop state report driven
by AS-interface presence. No isochronous streaming in
v5.5.6, so playback/capture remain out of scope.
Upstream Averyy/esp-uac2-host verified MIT (pushed
2026-12-29) by the parent; implementation is an
independent rewrite. Parent review caught and fixed two
walk-bound bugs (clamping the descriptor walk to
`sizeof(config_desc->val)` = 9, which made both walks
unreachable; the host library allocates the full
`wTotalLength` buffer) and the AC Header `wTotalLength`
offset. Implementation delegated to a
`pstack:poteto-agent` subagent under the Feature playbook;
parent reviewed the diff, ran deslop (comment-only edits),
and rebuilt independently. Build: `source ~/esp/esp-idf/export.sh
&& idf.py fullclean && idf.py build` in
`examples/esp32s3/uac2-host` succeeded with 0 `warning:`
occurrences; `uac2_host.bin` is 0x34aa0 bytes (216704).
README follows `docs/project-context/doc-standard.md`
(seven sections, relative build paths, no absolute lane
paths). Generated `build/` and `sdkconfig` were removed
before committing. No hardware was flashed or observed, so
hardware behaviour stays unobserved.

Evidence. Build exit 0 with 0 warnings; `uac2_host.bin`
0x34aa0 bytes. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 136. Round 61 new instance netlink-core

New instance `examples/esp32s3/netlink-core` (Sega Saturn
NetLink protocol parsing core): UART1 input (TX GPIO 17,
RX GPIO 16, 9600 baud) feeding a dial-string parser
(PPP / WAIT `#0XX#` / MATCH `#NXX#` / IGNORE), a call
state machine (IDLE, DIALING, WAITING_ANSWER, CONNECTED,
HANGUP) driven by RING/ata/NO CARRIER byte-stream
detection, an NL chunked-packet pack/unpack pair
(128-byte payload, 5 chunks, sequence-ordered
reassembly), and an HDLC/PPP negotiation skeleton
(FCS-16 X.25, LCP Configure-Ack / Terminate-Ack echo,
IPCP option logging). Boot self-tests cover NL
round-trip, dial parsing, and an LCP ack. Upstream
willll/ESP-SaturnModem-bridge verified MIT (pushed
2026-12-29) by the parent; implementation is an
independent rewrite. Scope is protocol-only: no USB
modem, no line-voltage circuit, no phone-line
simulation. Implementation delegated to a
`pstack:poteto-agent` subagent under the Feature playbook;
parent reviewed the diff, ran deslop (no slop found), and
rebuilt independently. Build: `source ~/esp/esp-idf/export.sh
&& idf.py fullclean && idf.py build` in
`examples/esp32s3/netlink-core` succeeded with 0
`warning:` occurrences; `netlink-core.bin` is 0x2f9b0
bytes (194992). README follows
`docs/project-context/doc-standard.md` (seven sections,
relative build paths, no absolute lane paths). Generated
`build/` and `sdkconfig` were removed before committing.
No hardware was flashed or observed, so hardware behaviour
stays unobserved.

Evidence. Build exit 0 with 0 warnings; `netlink-core.bin`
0x2f9b0 bytes. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 137. Round 62 new instance wifi-csi-flip

New instance `examples/esp32s3/wifi-csi-flip` (Wi-Fi CSI
signal-flip diagnostic): STA joins a target 2.4 GHz
network, enables the CSI callback (`esp_wifi_set_csi_rx_cb`,
legacy `wifi_csi_config_t` fields on ESP32-S3), pings the
gateway in sessions over a fixed window, and reports the
flip rate over serial: per-sample sign changes of the
first 8 I/Q pairs, normalized as flips / (samples * 8),
with a stable/flipping verdict at 0.05. Upstream
composedly13/Wiflip verified MIT (pushed 2026-12-29) by
the parent; implementation is an independent rewrite.
Serial report only; no WebUSB browser-burn flow.
Implementation delegated to a `pstack:poteto-agent`
subagent under the Feature playbook; parent reviewed the
diff, ran deslop (12 lines of dead state and unreachable
guards removed, behaviour unchanged), and rebuilt
independently. Build: `source ~/esp/esp-idf/export.sh
&& idf.py fullclean && idf.py build` in
`examples/esp32s3/wifi-csi-flip` succeeded with 0
`warning:` occurrences; `wifi-csi-flip.bin` is 0xb8710
bytes (755472). README follows
`docs/project-context/doc-standard.md` (seven sections,
relative build paths, no absolute lane paths). Generated
`build/` and `sdkconfig` were removed before committing.
No hardware was flashed or observed, so hardware behaviour
stays unobserved.

Evidence. Build exit 0 with 0 warnings; `wifi-csi-flip.bin`
0xb8710 bytes. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 138. Round 63 new instance csi-pose-rx

New instance `examples/esp32s3/csi-pose-rx` (single-board
RX CSI collection): STA mode without association, channel
configurable (default 1), promiscuous mode, ESP-NOW
receive callback that only counts packets, and the CSI
callback. Each CSI sample with at least 112 bytes becomes
one fixed 130-byte little-endian frame over UART1 at
921600 baud: magic `CP`, version 1, subcarrier count 56,
sequence, RSSI and channel from `rx_ctrl`, 56 uint16
per-subcarrier amplitudes `sqrt(I*I + Q*Q)` (no scaling),
`rx_ctrl` timestamp low 32 bits, and a byte-sum checksum.
No throttling, one frame per CSI callback; a stats task
reports frames, dropped, ESP-NOW count and frames/s on
the UART0 console every second. Upstream sel00000/csi-pose
verified by the parent with `gh api`: MIT, pushed
2026-12-24, top level includes `firmware/rx`, `firmware/tx`,
`host`, `train`; implementation is an independent rewrite
of the RX core only. No host Python inference, no
6-board array, no pose estimation. Implementation
delegated to a `pstack:poteto-agent` subagent under the
Feature playbook; parent reviewed the diff, ran deslop
(redundant reserved-field write and redundant checksum
modulo removed, behaviour unchanged), and rebuilt
independently. The delegate found ESP-IDF v5.5.6
`uart_write_bytes` takes no timeout argument and used the
three-argument form. Build: `source ~/esp/esp-idf/export.sh
&& idf.py fullclean && idf.py build` in
`examples/esp32s3/csi-pose-rx` succeeded with 0
`warning:` occurrences; `csi-pose-rx.bin` is 0xb6d00
bytes (748800). README follows
`docs/project-context/doc-standard.md` (seven sections,
relative build paths, no absolute lane paths). Generated
`build/` and `sdkconfig` were removed before committing.
No hardware was flashed or observed, so hardware behaviour
stays unobserved.

Evidence. Build exit 0 with 0 warnings; `csi-pose-rx.bin`
0xb6d00 bytes. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 139. Round 64 new instance weather-station

New instance `examples/esp32s3/weather-station` (BME280 I2C +
ST7735 SPI display subset): I2C port 0, SDA GPIO 8, SCL GPIO 9,
100000 Hz; SPI2_HOST SCLK GPIO 12, MOSI GPIO 11, MISO disabled;
ST7735 CS GPIO 5, DC GPIO 16, RST GPIO 17, BL GPIO 4 active high,
128x160 portrait, 20 MHz, gap X/Y 0; BME280 address 0x76
(configurable 0x76/0x77); sample interval 2000 ms. BME280 init
checks chip id 0x60, parses calibration registers 0x88-0xA1 and
0xE1-0xE7 into `bme280_calib_t`, sets ctrl_hum 0x01 and config
0xA0; each sample writes ctrl_meas 0x25 (forced, x1/x1/x1),
polls status 0xF3 (500 ms timeout), reads 8 bytes from 0xF7 and
applies Bosch datasheet t_fine compensation into
`weather_sample_t` (temp_c, humidity_pct, pressure_hpa, valid,
seq). Read failures log a warning and draw ERR rows; init
failures abort. Display uses an original 5x7 font and a 128x2
byte line buffer. Serial report per sample, e.g.
`seq=%lu temp=%.2f C humidity=%.2f %% pressure=%.2f hPa
valid=%d`. No OTA, no telemetry, no Wi-Fi, no NVS. Upstream
eMujakic/esp32-weather-station verified by the parent with
`gh api`: MIT, pushed 2026-12-29, README empty; pins derived
from its Kconfig only, implementation is an independent rewrite.
Implementation delegated to a `pstack:poteto-agent` subagent
under the Feature playbook (feature model qwen4-35b-a3b-ninfer
xhigh); parent reviewed the diff (compensation formulas checked
against the datasheet, GPIO Kconfig ranges widened 0-21 to 0-48,
README invert wording corrected to match the 0x21 init), ran
deslop (no slop found beyond those two fixes), and rebuilt
independently. Build: `source ~/esp/esp-idf/export.sh &&
idf.py fullclean && idf.py build` in
`examples/esp32s3/weather-station` succeeded with 0
`warning:` occurrences on ESP-IDF v5.5.6; `weather-station.bin`
is 0x39ff0 bytes (237552). README follows
`docs/project-context/doc-standard.md` (seven sections, relative
build paths, no absolute lane paths). Generated `build/` and
`sdkconfig` were removed before committing. No hardware was
flashed or observed, so hardware behaviour stays unobserved.

Evidence. Build exit 0 with 0 warnings; `weather-station.bin`
0x39ff0 bytes (237552). No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 140. Round 65 new instance mtcnn-core

New instance `examples/esp32s3/mtcnn-core` (MTCNN P-Net
candidate-box + regression + NMS core, plain-C downgrade):
synthetic 320x240 grayscale frame generated by a fixed-seed
LCG (seed 0x4D5443, background 0-63) with three planted 12x12
bright squares (240) at (32, 32), (160, 80) and (240, 140);
12x12 windows scanned at stride 4, score = bright-pixel
fraction (>= 128), threshold 600 permille; regression shrinks
width/height by `1.0 - 0.25 * score` and clamps to frame
bounds; NMS sorts by score descending and suppresses IoU
above 500 permille, cap 16 detections, pass interval
2000 ms. Data shapes `frame_t`, `candidate_t` and
`detection_t` per the Feature playbook. Thresholds are
per-mille ints because local kconfiglib rejects `float`
Kconfig entries. Serial report per pass:
`stage=pnet frame=%dx%d candidates=%d detections=%d`,
one `stage=pnet box=%d x=%d y=%d w=%d h=%d score=%.3f` per
detection, then a `summary` line. Upstream
mauriciobarroso/mtcnn_esp32s3 verified by the parent with
`gh api`: MIT, pushed 2023-04-19, ESP-IDF 5.0+ with
TFLite Micro. Local ESP-IDF v5.5.6 has no TFLite Micro /
TensorFlow Lite / esp-dl component, so the neural-network
stage is downgraded to deterministic synthetic scores; no
OV2640 camera, no pretrained weights, no Web preview.
Implementation is an independent rewrite. Delegated to a
`pstack:poteto-agent` subagent under the Feature playbook
(feature model qwen4-35b-a3b-ninfer xhigh); parent reviewed
the diff, independently replicated the LCG/scan/regression/
NMS arithmetic on the host (15 candidates, 15 detections,
3 score-1.0 center boxes), ran deslop (no slop found), and
rebuilt independently. Build: `source ~/esp/esp-idf/export.sh
&& idf.py fullclean && idf.py build` in
`examples/esp32s3/mtcnn-core` succeeded with 0
`warning:` occurrences on ESP-IDF v5.5.6; `mtcnn-core.bin`
is 0x28000 bytes (163840). README follows
`docs/project-context/doc-standard.md` (seven sections,
relative build paths, no absolute lane paths) and documents
the downgrade. Generated `build/` and `sdkconfig` were
removed before committing. No hardware was flashed or
observed, so hardware behaviour stays unobserved.

Evidence. Build exit 0 with 0 warnings; `mtcnn-core.bin`
0x28000 bytes (163840); host replica of the pipeline gives
15 candidates and 15 detections per pass. No hardware was
flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE.

## 141. Round 66 new instance elv1-sml

New instance `examples/esp32s3/elv1-sml` (SML telegram decoder
core from the ELV1 queue): UART1 input (TX GPIO 17, RX GPIO 16,
9600 baud), a pure protocol core in `sml.c` decoupled from
ESP-IDF. `sml_decoder_t` holds a byte-wise state machine
(SML_WAIT_START, SML_LENGTH, SML_DIVISOR, SML_START_BYTE,
SML_BODY, SML_END_BYTE, SML_CRC, SML_END_SEQ) for SML frames
(4 x 0x1B start, little-endian length covering divisor, start
byte, body, end byte and CRC, transport divisor 0x01 0x01,
start byte 0x76, end byte 0x0A, 4 x 0x1B end), CRC-16/CCITT
(poly 0x1021, init 0x0000, non-reflected) over the start
sequence through the end byte, and TLV decoding of
get_list_response value lists into OBIS registers delivered
through an `sml_obis_cb_t` callback. `main.c` is UART glue
only: uart_task feeds bytes, print_obis formats scaled values
and units, report_task prints frames_ok / frames_bad /
crc_fail / decode_fail / obis_seen periodically. A boot
self-test feeds a synthetic frame (OBIS 1-0:1.8.0*255, value
12345, scaler -1, unit 30 Wh) through the same parser.
Upstream verified by the parent with `gh api`: huirad/pysml
(MPL-2.0, pushed 2024-03-24) and lrswss/esp32-sml-multi-reader
(Apache-2.0, pushed 2023-04-08) ground the frame shape only;
GPL-3.0 and no-license candidates excluded. The implementation
is an independent first-principles rewrite; no upstream code
was copied. Host verification: `gcc -std=c11 -Wall -Wextra
-Werror` on sml.c plus a harness in /tmp fed a valid frame
(frames_ok=1, obis_seen=1, value 12345, scaler -1, unit 30),
a bad-CRC frame (crc_fail=1, frames_bad=1), and a truncated
stream that resynced on the next frame (frames_ok=2). Build:
`source ~/esp/esp-idf/export.sh && idf.py fullclean &&
idf.py build` in `examples/esp32s3/elv1-sml` succeeded with 0
`warning:` occurrences on ESP-IDF v5.5.6; `elv1-sml.bin` is
0x321d0 bytes (205264). README follows
`docs/project-context/doc-standard.md` (seven sections,
relative build paths). Generated `build/` and `sdkconfig`
were removed before committing. No hardware was flashed or
observed, so hardware behaviour stays unobserved.

Evidence. Build exit 0 with 0 warnings; `elv1-sml.bin`
0x321d0 bytes (205264); host harness HOST PASS (valid frame,
bad CRC, truncated resync). No hardware was flashed or
observed.

Verdict. VERIFIED (build only). Hardware behaviour
INCONCLUSIVE. ELV1 protocol evaluation INCONCLUSIVE.

## Round 67: saturn-netlink (Saturn NetLink dial/answer + PPP server subset)

New instance `examples/esp32s3/saturn-netlink/`. Answer-side
counterpart to `netlink-core`: serial input on UART1 feeds a
dial-string parser (PPP / WAIT `#0XX#` / MATCH `#NXX#` / IGNORE /
UNSUPPORTED), an answer state machine (IDLE, RINGING, ANSWERING,
CONNECTED, HANGUP) whose allowed transitions live in a static
`(from, to)` table, and an HDLC/PPP server: LCP Configure-Request
is Acked with echoed options, IPCP Configure-Request with a
`0.0.0.0` IP option is Acked with the server IP `192.168.0.1`,
Terminate-Request is Acked with stages reset, and entering
CONNECTED emits the server's own LCP and IPCP Configure-Requests.
Protocol-only subset: no USB modem, no line-voltage circuit, no
phone-line simulation. Four named startup self-tests cover dial
parsing, the transition table, the LCP Ack round trip, and the
IPCP zero-IP Ack. Upstream candidate verified by the parent with
`gh api repos/willll/ESP-SaturnModem-bridge`: MIT license, pushed
2026-12-30T02:27:27Z, PlatformIO-based. Independent rewrite; no
upstream code copied. Parent review fixed two defects before
commit: the IPCP IP-address option used length 4 instead of the
RFC length 6, and the connect IPCP frame wrote four bytes past an
eight-byte stack array. Build: `source ~/esp/esp-idf/export.sh &&
idf.py fullclean && idf.py build` in
`examples/esp32s3/saturn-netlink` on ESP-IDF v5.5.6 succeeded
with 0 `warning:` occurrences; `saturn-netlink.bin` is 0x2f800
bytes (194560). README follows the doc standard. No hardware was
flashed or observed.

Evidence. Build exit 0 with 0 warnings; `saturn-netlink.bin`
0x2f800 bytes (194560); upstream MIT via gh api; four named
self-tests present (device-side, not yet observed). No hardware
was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour INCONCLUSIVE.

## Round 68: elv1-tlv (SML TLV record walker)

New instance `examples/esp32s3/elv1-tlv/`. The TLV layer as its
own core, complementing `elv1-sml` (frame/CRC) and `elv1-decode`
(OBIS). `main/tlv.c` is ESP-IDF-free and exposes two walkers over
a named data shape (`tlv_cursor_t`, `tlv_record_t`, `tlv_status_t`,
`tlv_stats_t`): `tlv_walk_buffer` walks top-level records
(2-bit type, 6-bit length, 0x3F extended length summed in 6-bit
chunks capped at 0xFFFF, type 3 invalid, int length 0 or >8 and
bool length != 1 are length errors, truncation stops the walk)
and `tlv_extract_obis` parses value-list entries (optional entry
header, 6-byte OBIS with A byte <= 4, 0-2 optional ints, length-3
value list or bare int/octet value, scaler -6..6) into
`tlv_obis_cb_t` deliveries. Both walkers return a `consumed`
prefix so the UART task drops only processed bytes and keeps the
unconsumed tail on truncation without re-delivering entries.
`main.c` adds UART1 glue, OBIS formatting (unit table 27..37,
decimal scaling), a startup self-test (valid entry, truncated
extended length, bad OBIS A=9), and a periodic report task.
Upstream candidate verified with `gh api repos/huirad/pysml`:
MPL-2.0, pushed 2024-03-24T08:32:58Z, frame shape only.
Independent rewrite; no upstream code copied. Parent review
added the `consumed` return after spotting that keeping the
whole buffer on truncation would re-deliver entries, and removed
the then-unused `tlv_read_bool`. Build: `source
~/esp/esp-idf/export.sh && idf.py fullclean && idf.py build` in
`examples/esp32s3/elv1-tlv` on ESP-IDF v5.5.6 succeeded; after
fixing one unused-variable warning, a rebuild exited 0 with 0
`warning:` occurrences and `elv1-tlv.bin` is 0x31d20 bytes
(204064). Host harness (`gcc -std=c11 -Wall -Wextra -Werror`
over `tlv.c`) passed 7 cases: valid entry, extended length 70,
bad type rescan, truncated extended length, bad OBIS, truncated
payload, and consumed stopping at a partial entry. README
follows the doc standard. Generated `build/` and `sdkconfig`
were removed before committing. No hardware was flashed or
observed.

Evidence. Build exit 0 with 0 warnings; `elv1-tlv.bin` 0x31d20
bytes (204064); host harness HOST PASS (7 cases); upstream
MPL-2.0 via gh api. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour INCONCLUSIVE.

## Round 69: elv1-obis (OBIS register extractor from the ELV1 queue)

New instance `examples/esp32s3/elv1-obis/`. Text-line OBIS
extractor, complementing `elv1-decode` (binary SML), `elv1-sml`
(frame/CRC) and `elv1-tlv` (binary TLV walk). `main/obis.c` is
ESP-IDF-free and models the domain as a 12-entry static registry
(`obis_register_t`: code, name, unit, min/max) over branching.
`obis_parse_code` strictly parses `a-b:c.d.e*f` (each group
0..255); `obis_parse_line` accepts an optional `OBIS ` prefix,
validates code, decimal value, unknown register, unit and range
in that order, and reports `OBIS_OK` / `OBIS_BAD_CODE` /
`OBIS_UNKNOWN_REGISTER` / `OBIS_BAD_VALUE` / `OBIS_BAD_UNIT` /
`OBIS_OUT_OF_RANGE`. Registers cover energy import/export (Wh),
power and reactive power (W, var), three-phase voltage (V) and
current (A). `main.c` assembles UART1 lines (CR ignored, empty
lines skipped, over-long lines discarded), keeps a latest-value
cache only in `main.c`, prints accept/reject lines, and a
periodic report task prints counters plus one line per register.
Boot self-test covers valid energy/power/voltage/current lines,
unknown register, bad unit, out-of-range and bad code. Upstream
verified with `gh api repos/huirad/pysml`: MPL-2.0, pushed
2024-03-24T08:32:58Z, shape reference only. Independent rewrite;
no upstream code copied. Parent re-verified independently:
host harness (`gcc -std=c11 -Wall -Wextra -Werror` over
`obis.c`) HOST PASS (30 checks, 0 failures) covering all 12
registers, prefix, boundaries, unknown/bad unit/out-of-range/
bad code/bad value; `idf.py fullclean && idf.py build` on
ESP-IDF v5.5.6 exited 0 with 0 `warning:` occurrences and
`elv1-obis.bin` is 0x33760 bytes (210784). README follows
`docs/project-context/doc-standard.md`. Generated `build/` and
`sdkconfig` were removed before committing. No hardware was
flashed or observed.

Evidence. Build exit 0 with 0 warnings; `elv1-obis.bin` 0x33760
bytes (210784); host harness HOST PASS (30 checks, 0 failures);
upstream MPL-2.0 via gh api. No hardware was flashed or
observed.

Verdict. VERIFIED (build only). Hardware behaviour INCONCLUSIVE.

## Round 70: elv1-crc (SML CRC16-CCITT checksum verifier from the ELV1 queue)

New instance `examples/esp32s3/elv1-crc/`. CRC-only verifier,
complementing `elv1-sml` (full frame/CRC decode) and `elv1-tlv`
(TLV walk). `main/crc_check.c` is ESP-IDF-free and models the
frame as a state machine (`CRC_WAIT_START` -> `CRC_LENGTH` ->
`CRC_PAYLOAD` -> `CRC_FIELD` -> `CRC_END_SEQ`) over one
`crc_check_t`, with `crc_check_stats_t` counters (frames_ok,
frames_bad, crc_fail, bad_length, bad_framing). CRC16-CCITT
parameters: poly 0x1021, init 0x0000, MSB-first, no reflection,
no final xor; coverage runs from the first 0x1B through the
0x0A inclusive, excluding the CRC field and end sequence.
WAIT_START holds through a run of 0x1B and enters LENGTH on
the first non-0x1B byte once the run reaches 4, seeding the
CRC with exactly four 0x1B so a stray 0x1B glued to a frame
start still aligns. PAYLOAD validates divisor 0x01 0x01,
start byte 0x76 and end byte 0x0A; declared_len < 6 or above
max_len + 6 counts bad_length, other structural violations
count bad_framing; each failure resets to WAIT_START once.
Completed frames deliver `crc_frame_result_t` (declared_len,
computed, expected, ok) via callback; mismatch counts
crc_fail. `main.c` does UART1 glue only: per-frame
`frame len=... computed=0x... expected=0x... OK/FAIL` lines
and a periodic counter report. Boot self-test runs on a
separate local checker (report counters untouched): known
answer, valid frame, corrupted CRC. One correction to the
round brief: the brief paired init 0x0000 with check 0x29B1;
those are mutually exclusive for poly 0x1021 MSB-first.
Parent verified numerically (python3) that init 0x0000 gives
0x31C3 and 0x29B1 requires init 0xFFFF. Init 0x0000 was kept,
matching `elv1-sml` and real SML frames. Upstream verified
with `gh api repos/huirad/pysml`: MPL-2.0, pushed
2024-03-24T08:32:58Z, shape reference only. Independent
rewrite; no upstream code copied. Implementation delegated
to a `pstack:poteto-agent` subagent under the Feature
playbook (feature model qwen4-35b-a3b-ninfer); parent
reviewed the diff, ran its own host harness
(`gcc -std=c11 -Wall -Wextra -Werror`, HOST PASS, 6 cases:
known-answer one-shot and incremental, valid frame, CRC
mismatch, declared_len 0, resync after garbage) and
`idf.py fullclean && idf.py build` on ESP-IDF v5.5.6: exit
0, 0 `warning:` occurrences, `elv1-crc.bin` 0x2e200 bytes
(188928). Deslop: no comments in the C sources, no
defensive extras. README follows
`docs/project-context/doc-standard.md`. Generated `build/`
and `sdkconfig` were removed before committing. No hardware
was flashed or observed.

Evidence. Build exit 0 with 0 warnings; `elv1-crc.bin`
0x2e200 bytes (188928); parent host harness HOST PASS (6
cases); delegate host harness HOST PASS (10 cases); upstream
MPL-2.0 via gh api. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour INCONCLUSIVE.

## Round 71: elv1-frame (SML frame boundary detector from the ELV1 queue)

New instance `examples/esp32s3/elv1-frame/`. Boundary-only
detector, complementing `elv1-sml` (full frame/CRC decode),
`elv1-tlv` (TLV walk), `elv1-obis` (register extractor) and
`elv1-crc` (CRC16 verifier). `main/frame_detect.c` is
ESP-IDF-free and models the domain as a two-state machine
(`FRAME_WAIT_START` -> `FRAME_IN_FRAME`) over one
`frame_detect_t`, with `frame_detect_stats_t` counters
(frames_ok, frames_bad, missing_end, empty_frames, overlong,
garbage_bytes, bytes_seen). Start marker `0x1B` x4 + `0x01`,
end marker `0x1B` x4 + `0x1A`; `length` counts payload bytes
between markers and `ok` requires an end marker with
length > 0. A `0x1B` run of length >= 4 followed by `0x01`
inside a frame counts `missing_end` and resynchronises on the
new start; a run followed by any other byte counts as payload,
so embedded `0x1B` runs do not end a frame early. Payload
above `CONFIG_FRAME_MAX_FRAME_LEN` counts `overlong` and
drops the frame. `main.c` does UART1 glue only: per-frame
`frame len=... OK/FAIL` lines and a periodic counter report.
Boot self-test runs on a separate local detector (report
counters untouched): garbage then valid frame, empty frame,
missing end, embedded `0x1B` run, overlong (max 4), stray end
marker then valid frame. Upstream verified with `gh api
repos/huirad/pysml`: MPL-2.0, pushed 2024-03-24T08:32:58Z,
top-level contents LICENSE/README.md/ed300l.* only, shape
reference only. Independent rewrite; no upstream code copied.
Feature playbook used; single-owner implementation, no
subagents (one code-coupled instance, disjoint from other
lanes). Host harness (`gcc -std=c11 -Wall -Wextra -Werror`
over `frame_detect.c`) HOST PASS, 6 cases including a run of
5 x `0x1B` before `0x01` still starting a frame. One test
correction during development: a payload ending in a lone
`0x1B` merges into the end-marker run and is not separately
countable, so the embedded-run case terminates the run with
`0x42`. `idf.py fullclean && idf.py build` on ESP-IDF v5.5.6
exited 0 with 0 `warning:` occurrences and `elv1-frame.bin`
is 0x2e130 bytes (188720). Deslop: no comments in the C
sources, no defensive extras. README follows
`docs/project-context/doc-standard.md`. Generated `build/`
and `sdkconfig` were removed before committing. No hardware
was flashed or observed.

Evidence. Build exit 0 with 0 warnings; `elv1-frame.bin`
0x2e130 bytes (188720); host harness HOST PASS (6 cases);
upstream MPL-2.0 via gh api. No hardware was flashed or
observed.

Verdict. VERIFIED (build only). Hardware behaviour INCONCLUSIVE.

## Round 72: elv1-rate (SML telegram rate limiter from the ELV1 queue)

New instance `examples/esp32s3/elv1-rate/`. Sliding-window
arrival rate limiter, complementing `elv1-frame` (boundary
detection), `elv1-sml`, `elv1-tlv`, `elv1-obis` and `elv1-crc`.
Data shape named before code: `rate_limiter_t` owns one ring of
accepted arrival timestamps (fixed cap `RATE_LIMITER_MAX_HISTORY`
1024, `history_cap` clamps to it), `window_us`, `max_per_window`,
`history_cap` and `total_seen` / `accepted` / `dropped` counters;
`rate_limiter_snapshot_t` reports `in_window`, `rate_per_s`
(`in_window * 1e6 / window_us`), `accepted`, `dropped`,
`total_seen`. Window is the half-open interval `(now - window, now]`.
`rate_limiter_record` prunes expired timestamps by compaction and
accepts only when the in-window count is below `max_per_window`,
else counts `dropped`. `rate_limiter_snapshot` counts only, never
mutates, so it works on a `const` object. Zero `window_us`,
`max_per_window` or `history_cap` makes the limiter inert: every
record returns false and counts `dropped`. Future timestamps from
non-monotonic time stay in history but count in no window.
`main/rate_limiter.c` is pure C11 with injected `now_us`; `main.c`
does UART1 glue only: a run of >= 4 x `0x1B` followed by `0x01`
counts one arrival, both tasks guard the limiter with a FreeRTOS
mutex, and `report_task` prints one line per interval:
`rate window_s=... in_window=... rate_per_s=... accepted=...
dropped=... total=...`. Boot self-test runs on a local limiter:
burst of max+2 at t=0, then re-accept past the window, snapshot
rate checked. Upstream verified with `gh api repos/huirad/pysml`:
MPL-2.0, pushed 2024-03-24T08:32:58Z, shape reference only.
Independent rewrite; no upstream code copied. Feature playbook
used; implementation delegated to a `pstack:poteto-agent`
subagent (model qwen4-35b-a3b-ninfer, xhigh) as single owner of
one code-coupled instance, parent reviewed the diff and re-ran
the build. Host harness (`gcc -std=c11 -Wall -Wextra -Werror`
over `rate_limiter.c`) HOST PASS: accept to limit, drop beyond,
expiry re-admission, exact window boundary, snapshot rate math,
snapshot non-mutation, three zero-config inert cases,
non-monotonic time, history-cap eviction. `idf.py fullclean &&
idf.py build` on ESP-IDF v5.5.6 exited 0 with 0 `warning:`
occurrences and `elv1-rate.bin` is 0x2e0d0 bytes (188624).
Deslop: no comments in the C sources. README follows
`docs/project-context/doc-standard.md`. Generated `build/` and
`sdkconfig` were removed before committing. No hardware was
flashed or observed.

Evidence. Build exit 0 with 0 warnings; `elv1-rate.bin`
0x2e0d0 bytes (188624); host harness HOST PASS (10 cases);
upstream MPL-2.0 via gh api. No hardware was flashed or
observed.

Verdict. VERIFIED (build only). Hardware behaviour INCONCLUSIVE.

## Round 73: elv1-log (SML telegram event logger from the ELV1 queue)

New instance `examples/esp32s3/elv1-log/`. Telegram arrival
event logger, complementing `elv1-frame` (boundary detection),
`elv1-sml`, `elv1-tlv`, `elv1-obis`, `elv1-crc` and `elv1-rate`.
Data shape named before code: `elog_entry_t` owns `seq`,
`timestamp_us`, `byte_len`, first `obis[6]`, `has_obis` and
`obis_count`; `elog_t` owns one fixed ring capped at
`ELOG_MAX_CAPACITY` 256 plus `total` / `overwritten` /
`rejected` / `obis_seen` counters. `elog_append` rejects
negative timestamps and a NULL payload with nonzero length,
assigns `seq = total + 1`, overwrites the oldest entry when
full. `elog_snapshot` is read-only and reports the newest
entry; `elog_get_latest` indexes 0 as newest. OBIS summary is
a scan for octet headers `0x02 0x06` plus six code bytes with
first group at most 4, skipping the matched 8 bytes; it is a
summary heuristic, not a validated TLV decode, and values,
scaler and unit are out of scope. Capacity 0 makes the logger
inert. `main/elog.c` is pure C11 with injected `now_us`;
`main.c` does UART1 glue only: a run of >= 4 x `0x1B` followed
by `0x01` starts payload collection, `0x1B` runs inside the
payload are preserved with the next byte, `0x1B` x 4 followed
by `0x1A` logs the frame, overlong payloads are discarded, and
both tasks guard the logger with a FreeRTOS mutex. Report
prints one `log-report` count line then up to
`CONFIG_LOG_REPORT_LATEST` newest `log` lines. Boot self-test
runs on a local capacity-2 logger: three appends with
overwrite, latest ordering, snapshot counters, negative
timestamp rejection, inert capacity and scan checks. Upstream
verified with `gh api repos/huirad/pysml`: MPL-2.0, pushed
2024-03-24T08:32:58Z, top-level contents LICENSE/README.md/
ed300l.* only, shape reference only. Independent rewrite; no
upstream code copied. Feature playbook used; throughput
checkpoint: blocking gates were upstream verification and
branch cut from origin/main; shared mutable state is the
logger, serialized by a mutex because uart_task writes and
report_task reads; smallest safe decomposition is one owner
for one code-coupled instance, implemented directly with no
subagents, and no design was contested so interrogate was
skipped. Host harness (`gcc -std=c11 -Wall -Wextra -Werror`
over `elog.c`) HOST PASS: ring overwrite and latest order,
snapshot counters, negative timestamp, NULL payload, capacity
clamp and inert, OBIS scan and first-group filter.
`idf.py fullclean && idf.py build` on ESP-IDF v5.5.6 exited 0
with 0 `warning:` occurrences and `elv1-log.bin` is 0x31960
bytes (203104). Deslop: no comments in the C sources.
README follows `docs/project-context/doc-standard.md`.
Generated `build/` and `sdkconfig` were removed before
committing. No hardware was flashed or observed.

Evidence. Build exit 0 with 0 warnings; `elv1-log.bin`
0x31960 bytes (203104); host harness HOST PASS (9 checks);
upstream MPL-2.0 via gh api. No hardware was flashed or
observed.

Verdict. VERIFIED (build only). Hardware behaviour INCONCLUSIVE.

## Round 74: elv1-stats (SML telegram statistics aggregator from the ELV1 queue)

New instance `examples/esp32s3/elv1-stats/`. Per-OBIS statistics
aggregator, complementing `elv1-frame`, `elv1-sml`, `elv1-tlv`,
`elv1-obis`, `elv1-crc`, `elv1-log` and `elv1-rate`. Data shape named
before code: `estats_obis_t` owns `obis[6]`, window `count`, `sum`,
`min`, `max` and `has_value`; `estats_t` owns one fixed table capped
at `ESTATS_MAX_OBIS` 32 plus window and cumulative telegram/byte/OBIS
counters and `rejected` / `overflow` counters. `estats_init` clamps
capacity; capacity 0 makes the aggregator inert. `estats_telegram`
rejects negative timestamps and a NULL payload with nonzero length,
counts the telegram, then observes each decoded OBIS-value pair; a
new code on a full table counts `overflow` only. `estats_snapshot`
is read-only and copies the table; `estats_reset_window` clears
window counters and the table while keeping cumulative totals.
`estats_scan_values` is a bounded heuristic, not a full decode: it
finds octet headers `0x02 0x06` plus six code bytes with first group
at most 4, then tries skipping 2, 1, 0 preceding integer TLVs and
takes the first parse that leaves a value (a length-3 list reads
scaler, unit, value; otherwise one sign-extended big-endian integer
of 1..8 bytes). Host harness caught and fixed a first-draft flaw
where a bare value was consumed as a skipped optional int; the
skip-count fallback resolves it. `main/stats.c` is pure C11 with
injected `now_us`; `main.c` does UART1 glue only (same marker
framing as `elv1-log`), and both tasks guard the table with a
FreeRTOS mutex. Report prints one `stats-report` line then one
`stats` line per used OBIS, then resets the window. Boot self-test
runs on a local capacity-2 aggregator: scaler-list energy telegram
(value 100), direct negative power value (-56), totals, negative
timestamp rejection, table overflow, window reset, inert capacity
and scan checks. Upstream verified with `gh api repos/huirad/pysml`:
MPL-2.0, pushed 2024-03-24T08:32:58Z, top-level contents
LICENSE/README.md/ed300l.* only, shape reference only. Independent
rewrite; no upstream code copied. Feature playbook used; throughput
checkpoint: blocking gates were upstream verification and branch
cut from origin/main; shared mutable state is the stats table,
serialized by a mutex because uart_task writes and report_task
snapshots/resets; smallest safe decomposition is one owner for one
code-coupled instance, implemented directly with no subagents, and
no design was contested so interrogate was skipped. Host harness
(`gcc -std=c11 -Wall -Wextra -Werror` over `stats.c`) HOST PASS:
aggregation, sign extension, window bytes, negative timestamp,
overflow, reset preserving totals, inert, scan, capacity clamp.
`idf.py fullclean && idf.py build` on ESP-IDF v5.5.6 exited 0 with
0 `warning:` occurrences and `elv1-stats.bin` is 0x31DF0 bytes
(204272). Deslop: no comments in the C sources. README follows
`docs/project-context/doc-standard.md`. Generated `build/` and
`sdkconfig` were removed before committing. No hardware was flashed
or observed.

Evidence. Build exit 0 with 0 warnings; `elv1-stats.bin` 0x31DF0
bytes (204272); host harness HOST PASS (13 checks); upstream
MPL-2.0 via gh api. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour INCONCLUSIVE.

## Round 75: elv1-avg (SML telegram rolling average from the ELV1 queue)

New instance `examples/esp32s3/elv1-avg/`. Per-OBIS rolling average,
complementing `elv1-frame`, `elv1-sml`, `elv1-tlv`, `elv1-obis`,
`elv1-crc`, `elv1-log`, `elv1-rate` and `elv1-stats`. Data shape named
before code: `eavg_entry_t` owns `obis[6]`, a ring of `EAVG_MAX_WINDOW`
(32) `int64_t` samples, `head`, window `count`, cumulative `total` and
window `sum`; `eavg_t` owns one fixed table capped at `EAVG_MAX_OBIS`
(16) plus configured `window`, `used`, cumulative telegram/byte/sample
counters and `rejected` / `overflow` counters. `eavg_init` clamps
capacity and window; capacity 0 or window 0 makes the average inert.
`eavg_observe` appends while the window is not full, and when full
subtracts the sample at `head` from `sum` before overwriting it, so
`count` stays at the window length and `mean` reflects only the most
recent samples; a new code on a full table counts `overflow` only.
`eavg_telegram` rejects negative timestamps and a NULL payload with
nonzero length, counts the telegram, then observes each decoded
OBIS-value pair. `eavg_snapshot` is read-only and computes `mean`
(truncated division) and `mean_milli` (quotient plus remainder
fraction) from the window `sum` and `count`; there is no window reset,
so reports never clear the sliding window. `eavg_scan_values` is a
bounded heuristic, not a full decode: it finds octet headers
`0x02 0x06` plus six code bytes with first group at most 4, then tries
skipping 2, 1, 0 preceding integer TLVs and takes the first parse that
leaves a value (a length-3 list reads scaler, unit, value; otherwise
one sign-extended big-endian integer of 1..8 bytes). It returns the
number of pairs actually stored, so a caller never reads past its
output buffer. `main/avg.c` is pure C11 with injected `now_us`;
`main.c` does UART1 glue only (same marker framing as `elv1-stats`),
and both tasks guard the table with a FreeRTOS mutex. Report prints
one `avg-report` line then one `avg` line per used OBIS with
`window`, `count`, `total`, `sum`, `mean`, `mean_milli` and `full`.
Boot self-test runs on local tables: scaler-list energy telegram
(value 100), direct negative power value (-56), window eviction
(10, 20, 30, 40 at window 3 gives count 3, sum 90, mean 30), fractional
mean (1, 2, 2 gives mean 1, mean_milli 1666), negative timestamp
rejection, table overflow, window-0 and capacity-0 inertness and scan
checks. Upstream verified with `gh api repos/huirad/pysml`: MPL-2.0,
pushed 2024-03-24T08:32:58Z, top-level contents LICENSE/README.md/
ed300l.* and example.md only, shape reference only. Independent
rewrite; no upstream code copied. Feature playbook used; throughput
checkpoint: blocking gates were upstream verification and branch cut
from origin/main; shared mutable state is the average table,
serialized by a mutex because uart_task writes and report_task
snapshots; smallest safe decomposition is one owner for one
code-coupled instance, implemented directly with no subagents
(dispatch preamble, round 73/74 precedent), and no design was
contested so interrogate was skipped. Host harness
(`gcc -std=c11 -Wall -Wextra -Werror` over `avg.c`) HOST PASS:
aggregation, sign extension, window eviction and mean, fractional
mean_milli, negative timestamp, overflow, inert window 0 and
capacity 0, capacity/window clamp and scan (28 checks). The harness
caught two wrong test expectations (evicted sum and a full flag);
the core was correct in both cases. `idf.py fullclean && idf.py
build` on ESP-IDF v5.5.6 exited 0 with 0 `warning:` occurrences and
`elv1-avg.bin` is 0x32040 bytes (204864). Deslop: no comments in the
C sources. README follows `docs/project-context/doc-standard.md`.
Generated `build/` and `sdkconfig` were removed before committing.
No hardware was flashed or observed.

Evidence. Build exit 0 with 0 warnings; `elv1-avg.bin` 0x32040
bytes (204864); host harness HOST PASS (28 checks); upstream
MPL-2.0 via gh api. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour INCONCLUSIVE.

## Round 76: elv1-peak SML telegram peak tracker

New instance `examples/esp32s3/elv1-peak`: per-OBIS peak tracker
from the ELV1 queue. Each `epk_entry_t` keeps the maximum signed
value seen for an OBIS code, the first timestamp (microseconds,
injected by the caller) at which that peak occurred, the sample
count and the number of samples equal to the current peak. A
strictly larger value replaces peak and timestamp; an equal value
keeps the earliest timestamp and increments `peak_hits`; a smaller
value only increments `samples`, so an all-negative code peaks at
its largest negative value. Negative timestamps and all-zero OBIS
codes are rejected (`rejected` / `bad_obis` counters), capacity 0
is inert, and new codes beyond capacity count as `overflow`.
`epk_scan_values` scans `0x02 0x06` octet strings with first group
at most 4, tries skipping 2, 1 or 0 leading integer TLVs, then a
length-3 list (scaler, unit, value) or a direct sign-extended
big-endian integer of 1..8 bytes. `main.c` does UART1 glue only
(same marker framing as `elv1-avg` / `elv1-stats`); both tasks
guard the peak table with a FreeRTOS mutex. Report prints one
`peak-report` line then one `peak` line per used OBIS with
`peak`, `peak_timestamp_us`, `samples` and `peak_hits`. Boot
self-test runs on local tables: scaler-list energy telegram
(value 100, repeated so the earliest timestamp is kept), direct
negative power value (-56), rising and falling direct samples,
negative-only peak (-100 then -56), negative timestamp rejection,
all-zero OBIS rejection, table overflow, capacity-0 inertness and
scan checks. Upstream verified with `gh api repos/huirad/pysml`:
MPL-2.0 (not MIT/Apache/BSD), pushed 2024-03-24T08:32:58Z,
top-level contents LICENSE/README.md/ed300l.* and example.md
only, shape reference only. Independent rewrite; no upstream
code copied. Feature playbook used; throughput checkpoint:
blocking gates were upstream verification and branch cut from
origin/main; shared mutable state is the peak table, serialized
by a mutex because uart_task writes and report_task snapshots;
smallest safe decomposition is one owner for one code-coupled
instance, implemented directly with no subagents (dispatch
preamble, round 75 precedent), and no design was contested so
interrogate was skipped. Host harness (`gcc -std=c11 -Wall
-Wextra -Werror` over `peak.c`) HOST PASS: peak and timestamp,
equal-value earliest timestamp, negative-only peak, negative
timestamp, bad OBIS, overflow, inert capacity 0, capacity clamp
and scan (26 checks). `idf.py fullclean && idf.py build` on
ESP-IDF v5.5.6 exited 0 with 0 `warning:` occurrences and
`elv1-peak.bin` is 0x31ed0 bytes (204496). Deslop: no comments
in the C sources. README follows `docs/project-context/doc-standard.md`.
Generated `build/` and `sdkconfig` were removed before committing.
No hardware was flashed or observed.

Evidence. Build exit 0 with 0 warnings; `elv1-peak.bin` 0x31ed0
bytes (204496); host harness HOST PASS (26 checks); upstream
MPL-2.0 via gh api. No hardware was flashed or observed.

Verdict. VERIFIED (build only). Hardware behaviour INCONCLUSIVE.

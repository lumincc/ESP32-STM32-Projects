# Weather Station

## 目的

单块 ESP32-S3 通过 I2C 读取 BME280 温湿度气压传感器，按 Bosch 数据手册补偿公式换算为摄氏度、相对湿度与 hectopascal，并同时显示在 ST7735 SPI 彩屏上和通过 UART0 控制台串口输出。范围仅限采样、显示与串口报告，不包含 Wi-Fi、OTA、遥测服务器或 NVS。

## 原理

固件初始化 I2C 主机总线（`i2c_master` 驱动，端口 0，SDA GPIO 8，SCL GPIO 9，100000 Hz，内部上拉），添加 BME280 设备（默认 7 位地址 0x76）。初始化时读取芯片 ID 寄存器 0xD0 并校验为 0x60，读取两段校准数据（0x88–0xA1 共 25 字节与 0xE1–0xE7 共 7 字节）解析为 `bme280_calib_t`，写入 `ctrl_hum` 0xF2 = 0x01（湿度过采样 ×1）与 `config` 0xF5 = 0xA0（待机 1000 ms）。每次采样写入 `ctrl_meas` 0xF4 = 0x25（温度/气压过采样 ×1、强制模式），轮询状态寄存器 0xF3 的 measuring 位（超时 500 ms），再从 0xF7 读 8 字节原始数据（气压、温度 20 位，湿度 12 位）。补偿按数据手册浮点公式进行：温度先算 `t_fine`，气压与湿度补偿复用该 `t_fine`；结果组装为 `weather_sample_t`（`temp_c`、`humidity_pct`、`pressure_hpa`、`valid`、`seq`）。采样读取失败时记录警告、将样本标记为无效并继续循环，初始化失败才终止。

显示端使用 `spi_master` 驱动（`SPI2_HOST`，SCLK GPIO 12，MOSI GPIO 11，MISO 不使用，20 MHz，DMA 自动）。ST7735 初始化发送睡眠退出、像素格式 0x05、MADCTL、列/行地址（带 gap 偏移，默认 0）、电源与帧率寄存器、反显开启、显示开启，然后点亮背光（GPIO 4，高电平有效）。绘制使用自带 5×7 点阵字体（大写字母、数字与 `space - . % !` 及 `hPa` 所需的 `h`、`a`），以行缓冲区（128×2 字节）填充矩形，显示标题 `WEATHER` 与 `TEMP`、`HUM`、`PRES` 三行数值；样本无效时各数值行显示 `ERR`。主循环每 2000 ms（可配置）采样一次，串口打印一条样本行并刷新屏幕。

引脚默认值取自上游项目 eMujakic/esp32-weather-station 的 Kconfig（MIT 许可），仅作引脚/配置事实来源；本实例代码为独立重写，未复制上游代码。

## 接线

需要两个外部器件：BME280 温湿度气压传感器与 ST7735 128×160 彩屏。所有引脚均可在 `Weather Station Configuration` 中修改，下列为默认值。

| 信号 | 默认引脚 | 配置项 |
| --- | --- | --- |
| I2C SDA | GPIO 8 | `WEATHER_I2C_SDA_GPIO` |
| I2C SCL | GPIO 9 | `WEATHER_I2C_SCL_GPIO` |
| BME280 地址 | 0x76 | `WEATHER_BME280_ADDR`（0x76 / 0x77） |
| SPI SCLK | GPIO 12 | `WEATHER_SPI_SCLK_GPIO` |
| SPI MOSI | GPIO 11 | `WEATHER_SPI_MOSI_GPIO` |
| SPI MISO | 不使用 | `WEATHER_SPI_MISO_GPIO`（-1） |
| ST7735 CS | GPIO 5 | `WEATHER_DISPLAY_CS_GPIO` |
| ST7735 DC | GPIO 16 | `WEATHER_DISPLAY_DC_GPIO` |
| ST7735 RST | GPIO 17 | `WEATHER_DISPLAY_RST_GPIO` |
| ST7735 BL | GPIO 4 | `WEATHER_DISPLAY_BL_GPIO` |

I2C 总线默认端口 0（`WEATHER_I2C_PORT`），频率 100000 Hz（`WEATHER_I2C_FREQUENCY_HZ`）。BME280 的 SDA/SCL 接对应 GPIO，VCC/GND 接板载电源；ST7735 的 SCLK/MOSI/CS/DC/RST/BL 接对应 GPIO，VCC/GND 接板载电源。仅需 USB 数据线连接 ESP32-S3 开发板与主机，用于烧录与 UART0 控制台日志。

## 预期行为

启动后在 UART0 控制台打印 BME280 就绪行，此后每 2000 ms 打印一条样本行，形如：

```text
I (1234) weather_station: seq=0 temp=24.53 C humidity=45.21 % pressure=1013.24 hPa valid=1
```

采样失败时打印警告行，形如：

```text
W (1234) weather_station: seq=1 read failed: ESP_ERR_TIMEOUT
```

屏幕显示标题 `WEATHER` 与三行数值，形如 `24.5 C`、`45.2 %`、`1013.2 hPa`；样本无效时对应数值行显示 `ERR`。

## 构建

```sh
. ~/esp/esp-idf/export.sh
cd examples/esp32s3/weather-station
idf.py build
```

配置修改在 `idf.py menuconfig` 的 `Weather Station Configuration` 中完成，默认值见 `sdkconfig.defaults`。

## 烧录与验证

```sh
idf.py -p /dev/ttyUSB0 flash monitor
```

烧录由操作者执行。验证方法：UART0 控制台应出现就绪行与每 2000 ms 一条的样本行（字段 `seq`、`temp`、`humidity`、`pressure`、`valid`）；ST7735 屏幕应显示 `WEATHER` 标题与三行数值。未接入 BME280 时应看到 `read failed` 警告行与屏幕 `ERR`，固件保持循环。

## 状态

构建验证：VERIFIED，ESP-IDF v5.5.6 下 `idf.py build` 退出码 0，`warning:` 计数 0，`weather-station.bin` 大小 237552 字节（0x39ff0）。硬件验证：INCONCLUSIVE（未烧录、未监测，未接入 BME280 与 ST7735；烧录与串口监测未运行）。本实例不包含 OTA、遥测、Wi-Fi 与 NVS。

# MTCNN Core

## 目的

单块 ESP32-S3 实现 MTCNN P-Net 候选框生成、回归与 NMS 的纯 C 核心闭环：确定性合成灰度帧、12×12 滑动窗口打分、阈值筛选、尺寸回归、IoU 非极大值抑制，检测结果经 UART0 控制台串口输出。范围仅限该核心的几何与打分逻辑，不包含摄像头、神经网络推理、预训练权重或 Web 预览。

本地 ESP-IDF v5.5.6 的 `components` 中没有 TFLite Micro / TensorFlow Lite / esp-dl，因此本实例不做神经网络推理，改为降级实现：帧由固定种子 LCG 确定性生成，窗口分数为亮像素占比，回归为由分数决定的确定性缩放。数据形状与上游 MTCNN 的 P-Net 候选框流程对应，但代码为独立重写，未复制上游代码。

## 原理

帧 `frame_t` 为 `CONFIG_MTCNN_FRAME_WIDTH` × `CONFIG_MTCNN_FRAME_HEIGHT` 的 `uint8` 灰度缓冲（默认 320×240）。每轮用固定种子 `0x4D5443` 的 LCG 填充背景（像素值 0–63 的暗噪声），再在固定位置 `(32, 32)`、`(160, 80)`、`(240, 140)` 种植 3 个 12×12 的亮方块（像素值 240）。每个方块恰好对齐一个扫描窗口，因此每个方块有且仅有一个分数为 1.0 的窗口。

扫描以步长 `CONFIG_MTCNN_STRIDE`（默认 4）遍历 12×12 窗口，分数为窗口内亮像素（`>= 128`）占比，保留分数达到 `CONFIG_MTCNN_SCORE_THRESHOLD_PERMILLE`（默认 600，即 0.6）的候选 `candidate_t`（`x`、`y`、`w`、`h`、`score` 与回归偏移 `dx`、`dy`、`dw`、`dh`；合成核心中偏移为 0）。回归将宽高按 `w' = w * (1.0 - 0.25 * score)` 缩小并钳制到帧边界，得到 `detection_t`。NMS 按分数从高到低排序，IoU 高于 `CONFIG_MTCNN_NMS_IOU_PERMILLE`（默认 500，即 0.5）的检测被抑制，结果上限为 `CONFIG_MTCNN_MAX_DETECTIONS`（默认 16）。每轮间隔 `CONFIG_MTCNN_INTERVAL_MS`（默认 2000 ms）。

配置项为千分比整数，因为本地 kconfiglib 不支持 `float` 类型的 Kconfig 定义；600 与 500 分别对应 0.6 与 0.5。

## 接线

无外部器件。仅需 USB 数据线连接 ESP32-S3 开发板与主机，用于烧录与 UART0 控制台日志。所有参数均可在 `MTCNN Core Configuration` 中修改，默认值见 `sdkconfig.defaults`。

## 预期行为

启动后每 2000 ms 打印一组日志，形如：

```text
I (1234) mtcnn_core: stage=pnet frame=320x240 candidates=15 detections=15
I (1234) mtcnn_core: stage=pnet box=0 x=32 y=32 w=9 h=9 score=1.000
I (1234) mtcnn_core: stage=pnet box=1 x=160 y=80 w=9 h=9 score=1.000
I (1234) mtcnn_core: stage=pnet box=2 x=240 y=140 w=9 h=9 score=1.000
...
I (1234) mtcnn_core: stage=pnet summary candidates=15 detections=15
```

默认配置下每轮确定性地得到 15 个候选与 15 个检测：每个亮方块贡献 1 个分数 1.0 的中心框与 4 个分数约 0.667 的邻接框，NMS 不抑制任何框。帧生成使用固定种子，每轮输出相同。

## 构建

```sh
. ~/esp/esp-idf/export.sh
cd examples/esp32s3/mtcnn-core
idf.py build
```

配置修改在 `idf.py menuconfig` 的 `MTCNN Core Configuration` 中完成，默认值见 `sdkconfig.defaults`。

## 烧录与验证

```sh
idf.py -p /dev/ttyUSB0 flash monitor
```

烧录由操作者执行。验证方法：UART0 控制台每 2000 ms 应出现一组 `stage=pnet` 日志，首行为 `frame=320x240 candidates=15 detections=15`，随后 15 行 `box=` 检测行（含 3 个 `score=1.000` 的中心框），末行为 `summary`。每轮输出应完全相同。

## 状态

构建验证：VERIFIED，ESP-IDF v5.5.6 下 `idf.py build` 退出码 0，`warning:` 计数 0，`mtcnn-core.bin` 大小 163840 字节（0x28000）。硬件验证：INCONCLUSIVE（未烧录、未监测）。本实例不包含摄像头、TFLite Micro、预训练权重、Web 预览、Wi-Fi、OTA 与 NVS。

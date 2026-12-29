# can-control — STM32F407 CAN control template

## 目的

Template for CAN-based motor control on CAN1: accept setpoint/feedback
frames, run a pure C99 PID, and reply with the computed output. M3508
motor and SBUS input are optional extensions of this single-CAN core.

## 原理

PA11/PA12 are `GPIO_AF9_CAN1` pins. `HAL_CAN_Init()` configures CAN1 at
500 kHz (prescaler 8, SJW 1TQ, BS1 13TQ, BS2 2TQ, normal mode) from the
42 MHz APB1 clock. A 32-bit ID-mask filter bank 0 accepts all frames into
FIFO0; `CAN_IT_RX_FIFO0_MSG_PENDING` drives `HAL_CAN_RxFifo0MsgPendingCallback`.
Frames with DLC >= 2 carry setpoint (bytes 0-1, LE) and feedback (bytes
2-3, LE); the PID (kp 2.0, ki 0.1, kd 0.05, output clamp +/-10000)
computes a reply sent at ID 0x200. A hello frame (ID 0x100) is sent at
startup. Status prints over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite; reference TiTyBakaNeko/stm32-can-control-template (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| CAN1 TX | PA11 | CAN transceiver, 500 kHz |
| CAN1 RX | PA12 | CAN transceiver, 500 kHz |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `can ready`, then `pid ok` for each valid
received frame. The board transmits a hello frame (ID 0x100) at startup
and replies at ID 0x200 with the PID output and echoed setpoint.

## 构建

```sh
cmake -S examples/stm32f4/can-control -B build/can-control \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/can-control
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with a CAN
transceiver and a second CAN node sending setpoint/feedback frames.

## 状态

Build VERIFIED (Round 9). Hardware INCONCLUSIVE — CAN terminal and
M3508/SBUS availability were not confirmed and flashing/CAN traffic
were not run.

## 深度文档

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| CAN1 TX | PA11 | `GPIO_AF9_CAN1` | 500 kHz |
| CAN1 RX | PA12 | `GPIO_AF9_CAN1` | 500 kHz |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | status |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | status |

### 关键参数与调优

- CAN1: prescaler 8, SJW 1TQ, BS1 13TQ, BS2 2TQ (500 kHz from 42 MHz APB1).
- Filter: 32-bit ID-mask, bank 0, all frames to FIFO0.
- Frame format: setpoint bytes 0-1 LE, feedback bytes 2-3 LE, DLC >= 2.
- PID: kp 2.0, ki 0.1, kd 0.05, output clamp +/-10000; reply ID 0x200.
- Startup hello: ID 0x100, bytes 0x01, 0x02.

### 故障排查

- No `can ready`: board not flashed or USART2 not attached.
- No `pid ok`: no CAN traffic, transceiver not wired, or bus not terminated.
- Replies missing: sending node uses a different bitrate (check 500 kHz).

## 深度文档（Round 33）

### 原理与数据流

CAN1 on PA11/PA12 (`GPIO_AF9_CAN1`) runs at 500 kHz from the
42 MHz APB1 clock (prescaler 8, SJW 1TQ, BS1 13TQ, BS2 2TQ,
normal mode). A 32-bit ID-mask filter bank 0 accepts all
frames into FIFO0; `CAN_IT_RX_FIFO0_MSG_PENDING` drives
`HAL_CAN_RxFifo0MsgPendingCallback`. Frames with DLC >= 2
carry setpoint (bytes 0-1, little-endian) and feedback
(bytes 2-3, little-endian). A pure C99 PID (kp 2.0, ki 0.1,
kd 0.05, output clamp +/-10000) computes a reply sent at ID
0x200 with the PID output and the echoed setpoint. A hello
frame (ID 0x100, bytes 0x01, 0x02) is sent at startup. Status
prints over USART2 (PA2/PA3, 115200 8N1). M3508 motor and
SBUS input are optional extensions of this single-CAN core;
neither is wired in this build.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| CAN1 TX | PA11 | `GPIO_AF9_CAN1` | 500 kHz |
| CAN1 RX | PA12 | `GPIO_AF9_CAN1` | 500 kHz |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | status |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | status |
| Device | CAN transceiver | CAN bus | 500 kHz, terminated |

### 关键参数与调优

- Bitrate: prescaler 8, SJW 1TQ, BS1 13TQ, BS2 2TQ (500 kHz
  from 42 MHz APB1). Both nodes must use the same bitrate.
- Filter: 32-bit ID-mask, bank 0, all frames to FIFO0 — widen
  or narrow the mask only when a specific ID set is required.
- Frame format: setpoint bytes 0-1 LE, feedback bytes 2-3
  LE, DLC >= 2; short frames are ignored.
- PID: kp 2.0, ki 0.1, kd 0.05, output clamp +/-10000;
  reply ID 0x200.
- Startup hello: ID 0x100, bytes 0x01, 0x02.
- Bus termination: 120 ohm at each end; a single-node bus
  without termination may still work but is unreliable.

### 预期输出与故障排查

- Expected: `can ready`, then `pid ok` per valid received
  frame; hello at ID 0x100, replies at ID 0x200.
- No `can ready`: board not flashed or USART2 not attached.
- No `pid ok`: no CAN traffic, transceiver not wired, or bus
  not terminated — check PA11/PA12 and the second node.
- Replies missing: sending node uses a different bitrate
  (check 500 kHz); also confirm TX/RX are not swapped.
- `pid ok` but output wrong: setpoint/feedback byte order
  (LE) mismatched with the sending node.

## 深度文档（Round 36）

### 原理与数据流

`can_init()` configures CAN1 at 500 kHz (prescaler 8, SJW
1TQ, BS1 13TQ, BS2 2TQ, normal mode, auto-bus-off,
auto-retransmission and auto-wake-up disabled), installs
a 32-bit ID-mask filter bank 0 with all mask fields 0
(accept everything into FIFO0), activates
`CAN_IT_RX_FIFO0_MSG_PENDING`, and starts the peripheral.
`HAL_CAN_RxFifo0MsgPendingCallback` pops one frame with
`HAL_CAN_GetRxMessage`; frames with DLC >= 2 are decoded
as little-endian setpoint (bytes 0-1) and feedback
(bytes 2-3), run through a single static PID instance
(kp 2.0, ki 0.1, kd 0.05, clamp +/-10000), and answered
with a 4-byte reply at ID 0x200 (output bytes 0-1 LE,
setpoint echo bytes 2-3 LE), then `pid ok` is printed.
`can_send()` uses `HAL_CAN_AddTxMessage` with
`TransmitGlobalTime` disabled and ignores the returned
mailbox. `main` sends a hello frame (ID 0x100, bytes
0x01, 0x02) once at startup, then idles. The PID state
persists across frames because `pid` is `static` inside
the callback.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| CAN1 TX | PA11 | `GPIO_AF9_CAN1` | 500 kHz |
| CAN1 RX | PA12 | `GPIO_AF9_CAN1` | 500 kHz |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | status |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | status |
| Device | CAN transceiver | CAN bus | 500 kHz, terminated |

### 关键参数与调优

- Bitrate: prescaler 8, SJW 1TQ, BS1 13TQ, BS2 2TQ (500 kHz
  from 42 MHz APB1). Both nodes must use the same bitrate.
- Filter: 32-bit ID-mask, bank 0, all frames to FIFO0 —
  the mask of 0 means no ID is filtered out; tighten it
  only when a specific ID set is required.
- `AutoRetransmission` disabled: a failed frame is dropped
  instead of retried; `AutoBusOff` disabled keeps the node
  on the bus after errors — both are template choices.
- PID state is a single static instance shared by all
  frames; per-ID control needs one PID per source ID.
- Reply format: output bytes 0-1 LE, setpoint echo bytes
  2-3 LE — the sending node must decode the same order.
- Hello frame: ID 0x100, bytes 0x01, 0x02, sent once.

### 预期输出与故障排查

- Expected: `can ready`, hello at ID 0x100, then `pid ok`
  per valid received frame with replies at ID 0x200.
- No `can ready`: board not flashed or USART2 not attached.
- No `pid ok`: no CAN traffic, transceiver not wired, bus
  not terminated, or frames with DLC < 2 (silently ignored).
- Replies missing: sending node uses a different bitrate
  (check 500 kHz); also confirm TX/RX are not swapped.
- `pid ok` but output wrong: setpoint/feedback byte order
  (LE) mismatched with the sending node.

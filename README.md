# BUNKER 遥控桥接项目

## 一、项目概述

本项目基于 **ESP32-S3-WROOM-1U** 实现 BUNKER 机器人的无线遥控桥接：

1. **BLE 手柄 → 上位机**：ESP32 作为 BLE Central 连接 BLE HID 手柄，解析摇杆/按键数据，通过串口上报给 Ubuntu 上位机进行仲裁。
2. **上位机 → CAN 底盘**：上位机将仲裁后的 `geometry_msgs/Twist` 指令下发给 ESP32，ESP32 通过 **SN65HVD230 CAN 模块** 按 BUNKER 协议驱动底盘运动。

整个系统采用分层组件化设计，新增模块统一放在 `components/BRIDGE/` 下，风格与现有 `components/BSP` 保持一致。

---

## 二、硬件平台

| 模块 | 型号/说明 |
|------|----------|
| 主控 | ESP32-S3-WROOM-1U |
| 无线遥控 | BLE HID 手柄（可配置广播名） |
| CAN 收发器 | SN65HVD230 |
| 底盘 | AgileX BUNKER |
| 上位机 | Ubuntu 20.04 + ROS |

---

## 三、系统架构

```
┌─────────────┐      BLE      ┌──────────────┐      UART      ┌─────────────────┐
│  BLE 手柄   │ ◄────────────► │   ESP32-S3   │ ◄────────────► │  Ubuntu 上位机  │
└─────────────┘                │              │                │  (ROS 仲裁节点) │
                               │              │                └─────────────────┘
                               │  BRIDGE 组件 │                          │
                               │              │                          │ Twist
                               │              │                          ▼
                               │              │                ┌─────────────────┐
                               │              │      CAN       │   BUNKER 底盘   │
                               └──────────────┘ ◄────────────► └─────────────────┘
```

### 3.1 新增组件 `components/BRIDGE/`

| 模块 | 文件 | 主要职责 |
|------|------|---------|
| 全局配置 | `bridge_config.h` | 引脚、波特率、协议参数、任务优先级、目标手柄名等 |
| 串口协议 | `bridge_protocol.h/.c` | 帧打包/解包、CRC8、状态机解析 |
| UART 驱动 | `bridge_uart.h/.c` | 上位机串口初始化、接收任务、帧发送 |
| CAN 驱动 | `bridge_can.h/.c` | TWAI/CAN 初始化、BUNKER `0x221` 运动控制帧发送 |
| 指令管理 | `bridge_cmd.h/.c` | 手柄/Twist 状态共享、CAN 20ms 周期任务、超时保护 |
| BLE 手柄 | `bridge_ble_gamepad.h/.c` | BLE Central 扫描连接、HID Report 通知解析 |

---

## 四、主要函数说明

### 4.1 `bridge_uart`

```c
esp_err_t bridge_uart_init(void);
bool bridge_uart_send_frame(uint8_t cmd, const uint8_t *payload, uint8_t plen);
```

- `bridge_uart_init`：初始化 `UART_NUM_1`，引脚和波特率由 `bridge_config.h` 定义，启动接收任务。
- `bridge_uart_send_frame`：按协议打包并发送一帧数据到上位机。

### 4.2 `bridge_can`

```c
esp_err_t bridge_can_init(void);
esp_err_t bridge_can_send_motion(float linear_x_mps, float angular_z_rps);
esp_err_t bridge_can_send_zero(void);
```

- `bridge_can_init`：初始化 TWAI，配置为 **500 Kbps**。
- `bridge_can_send_motion`：将线速度/角速度转换为 BUNKER 协议格式并发送 `0x221` 帧。
- `bridge_can_send_zero`：发送零速帧，用于停止或超时保护。

### 4.3 `bridge_cmd`

```c
esp_err_t bridge_cmd_init(void);
esp_err_t bridge_cmd_update_gamepad(const bridge_gamepad_state_t *gp);
esp_err_t bridge_cmd_update_twist(const bridge_twist_t *tw);
esp_err_t bridge_cmd_get_twist(bridge_twist_t *tw);
esp_err_t bridge_cmd_start_can_task(void);
```

- `bridge_cmd_update_gamepad`：更新手柄状态并立即通过串口上报上位机。
- `bridge_cmd_update_twist`：更新上位机下发的 Twist 指令。
- `bridge_cmd_get_twist`：读取当前 Twist，若超过 `BRIDGE_TWIST_TIMEOUT_MS` 未更新则返回超时。
- `bridge_cmd_start_can_task`：启动 20ms 周期 CAN 发送任务。

### 4.4 `bridge_protocol`

```c
uint8_t  bridge_crc8(const uint8_t *data, uint16_t len);
uint16_t bridge_protocol_pack(uint8_t cmd, const uint8_t *payload, uint8_t plen,
                              uint8_t *out, uint16_t out_len);
void     bridge_protocol_pack_gamepad(const bridge_gamepad_state_t *gp, uint8_t *out);
bool     bridge_protocol_unpack_twist(const uint8_t *in, uint8_t len, bridge_twist_t *tw);
void     bridge_protocol_init(bridge_protocol_callback_t cb);
void     bridge_protocol_feed(const uint8_t *data, uint16_t len);
```

- `bridge_protocol_pack`：将命令字和 payload 打包为完整帧。
- `bridge_protocol_feed`：向解析器喂字节，收到完整帧后调用回调函数。
- `bridge_protocol_unpack_twist`：从 payload 解包 `geometry_msgs/Twist`。

### 4.5 `bridge_ble_gamepad`

```c
esp_err_t bridge_ble_gamepad_init(void);
esp_err_t bridge_ble_gamepad_start(void);
```

- `bridge_ble_gamepad_init`：初始化 BT 控制器、Bluedroid、注册 GAP/GATT 回调。
- `bridge_ble_gamepad_start`：启动扫描并自动连接目标手柄（名称在 `bridge_config.h` 中配置）。

---

## 五、通信协议

### 5.1 上位机串口帧格式

```
[SOF0][SOF1][LEN][CMD][PAYLOAD...][CRC8]
```

- `SOF0 = 0xAA`，`SOF1 = 0x55`
- `LEN`：从 `CMD` 到 `CRC8` 的总字节数
- `CRC8`：对 `LEN + CMD + PAYLOAD` 计算 CRC-8/MAXIM（poly = 0x31）

### 5.2 命令字

| 命令字 | 方向 | 说明 | Payload |
|--------|------|------|---------|
| `0x01` | ESP32 → 上位机 | 手柄状态 | `bridge_gamepad_state_t`（16 字节） |
| `0x02` | 上位机 → ESP32 | Twist 控制指令 | 6 个 float（小端） |
| `0x03` | 双向 | 心跳帧 | 无或自定义 |

### 5.3 BUNKER CAN 控制帧

- 帧 ID：`0x221`
- 周期：20 ms
- 波特率：500 Kbps

| 字节 | 含义 |
|------|------|
| `byte[0]` | `0x01`：CAN 控制模式 |
| `byte[1..2]` | 线速度 X（m/s × 1000），有符号 int16，大端 |
| `byte[3..4]` | 角速度 Z（rad/s × 1000），有符号 int16，大端 |
| `byte[5..7]` | 保留 `0x00` |

---

## 六、配置说明

所有硬件相关配置集中在 `components/BRIDGE/bridge_config.h`：

```c
/* 上位机串口 */
#define BRIDGE_UART_PORT     UART_NUM_1
#define BRIDGE_UART_TX_PIN   GPIO_NUM_17
#define BRIDGE_UART_RX_PIN   GPIO_NUM_18
#define BRIDGE_UART_BAUDRATE 115200

/* TWAI/CAN */
#define BRIDGE_TWAI_TX_PIN   GPIO_NUM_6
#define BRIDGE_TWAI_RX_PIN   GPIO_NUM_7
#define BRIDGE_TWAI_BAUDRATE 500000

/* BLE 手柄 */
#define BRIDGE_BLE_TARGET_NAME "Gamepad"
```

> **注意**：请根据实际接线修改引脚。ESP32-S3 的 GPIO19/20 为 USB 专用，不建议用于 TWAI。

---

## 七、编译与烧录

```bash
idf.py fullclean
idf.py menuconfig   # 确认 Bluetooth -> Bluedroid Enable 已勾选
idf.py build
idf.py flash
idf.py monitor
```

---

## 八、调试与注意事项

1. **BLE 手柄兼容性**：当前按标准 BLE HID Gamepad 实现。若手柄 Report 格式不同，请根据日志中的原始 Report 数据修改 `bridge_ble_gamepad.c` 中的 `gamepad_parse_report()`。
2. **Twist 超时保护**：若 500 ms 内未收到上位机 Twist，CAN 任务会自动发送零速。
3. **串口冲突**：上位机串口使用 `UART_NUM_1`，避免与 `UART_NUM_0`（日志/控制台）冲突。
4. **字节序**：Twist 的 6 个 float 默认使用小端，与 x86/ARM 上位机一致；如上位机使用大端，请同步修改 `bridge_protocol.c` 中的打包/解包逻辑。

---

## 九、文件结构

```
BUNKER_remote_control/
├── components/
│   ├── BSP/                # 原有外设模块（未改动）
│   └── BRIDGE/             # 新增桥接模块
│       ├── bridge_config.h
│       ├── bridge_protocol.h/.c
│       ├── bridge_uart.h/.c
│       ├── bridge_can.h/.c
│       ├── bridge_cmd.h/.c
│       ├── bridge_ble_gamepad.h/.c
│       └── CMakeLists.txt
├── main/
│   ├── main.c
│   └── CMakeLists.txt
├── sdkconfig
├── README.md
└── BUNKER用户手册_20210802(3).pdf
```

# BUNKER 遥控桥接工作汇报

**日期**：2026-07-10  
**目标**：在 ESP32-S3-WROOM-1U 上实现 BLE 手柄接收 + 上位机串口通信 + CAN 驱动 BUNKER 底盘。

---

## 一、已完成工作

### 1. 项目分析与协议梳理
- 阅读了 `BUNKER用户手册_20210802(3).pdf`，提取出 CAN 运动控制帧格式：
  - 帧 ID：`0x221`
  - 周期：20 ms
  - `byte[0]`：`0x01`（CAN 控制模式）
  - `byte[1..2]`：线速度 X（m/s）× 1000，有符号 int16，大端
  - `byte[3..4]`：角速度 Z（rad/s）× 1000，有符号 int16，大端
  - `byte[5..7]`：保留 `0x00`
- 确认项目使用 **ESP-IDF v5.1.2**，目标芯片 **ESP32-S3**。

### 2. 新增组件 `components/BRIDGE/`
按照现有 `components/BSP` 的风格，新增以下模块：

| 文件 | 职责 |
|------|------|
| `bridge_config.h` | 引脚、波特率、协议参数、任务优先级等可配置宏 |
| `bridge_protocol.h/.c` | 串口帧协议：帧头 `0xAA 0x55` + LEN + CMD + PAYLOAD + CRC8（MAXIM poly=0x31） |
| `bridge_uart.h/.c` | UART1 初始化 + 接收任务 + 帧发送 |
| `bridge_can.h/.c` | TWAI/CAN 初始化（500 Kbps）+ `0x221` 运动控制帧发送 |
| `bridge_cmd.h/.c` | 手柄状态 / Twist 控制指令共享 + CAN 20 ms 周期发送任务 + Twist 超时保护 |
| `bridge_ble_gamepad.h/.c` | BLE Central 扫描、连接 BLE HID 手柄、使能 Report 通知、解析摇杆/按键 |
| `CMakeLists.txt` | 注册 BRIDGE 组件，依赖 `driver`、`bt`、`freertos`、`log` |

### 3. 更新主程序与构建配置
- 重写 `main/main.c`：初始化 NVS、协议解析器、串口、CAN、BLE，启动 CAN 周期任务。
- 更新 `main/CMakeLists.txt`：添加 `REQUIRES BRIDGE nvs_flash`。
- 修改 `sdkconfig`：开启 `CONFIG_BT_ENABLED`、`CONFIG_BT_BLUEDROID_ENABLED`、`CONFIG_BT_GATTC_ENABLE`、`CONFIG_BT_BLE_42_FEATURES_SUPPORTED` 等。

### 4. 串口帧协议定义
- `CMD_GAMEPAD (0x01)`：ESP32 → 上位机，payload 为 `bridge_gamepad_state_t`（4 轴 int16 + 按键 uint16 + 方向 uint8）。
- `CMD_TWIST (0x02)`：上位机 → ESP32，payload 为 6 个 float（小端），对应 `geometry_msgs/Twist`。
- `CMD_HEARTBEAT (0x03)`：预留心跳。
- Twist 超过 500 ms 未更新，CAN 任务自动发送零速，保证安全。

---

## 二、目录结构变更

```
components/
└── BRIDGE/
    ├── bridge_config.h
    ├── bridge_protocol.h
    ├── bridge_protocol.c
    ├── bridge_uart.h
    ├── bridge_uart.c
    ├── bridge_can.h
    ├── bridge_can.c
    ├── bridge_cmd.h
    ├── bridge_cmd.c
    ├── bridge_ble_gamepad.h
    ├── bridge_ble_gamepad.c
    └── CMakeLists.txt
main/
    ├── main.c          (重写)
    └── CMakeLists.txt  (更新)
sdkconfig             (开启 BLE 相关配置)
work_report_20260710.md (本文件)
```

---

## 三、当前遇到的问题

### 1. 无法在本地完成完整编译验证
- 已确认当前 Shell 环境为 **MSys/Mingw**，ESP-IDF v5.1.2 的 `idf.py` 已不支持该环境，直接运行会提示：
  ```
  MSys/Mingw is no longer supported.
  ```
- 尝试切换 Windows CMD / PowerShell 调用也未能成功捕获输出。
- **影响**：无法在此自动完成 `idf.py build` 验证，需要你在 **ESP-IDF Command Prompt / VS Code 插件环境** 中执行编译。
- **建议操作**：
  ```bash
  idf.py fullclean
  idf.py build
  ```
  若 `sdkconfig` 报错，可运行 `idf.py menuconfig` 重新保存一次配置。

### 2. 硬件引脚采用默认值，需你确认
由于项目中未给出 UART/CAN 实际接线，我在 `bridge_config.h` 中使用了默认值：

```c
#define BRIDGE_UART_TX_PIN  GPIO_NUM_17
#define BRIDGE_UART_RX_PIN  GPIO_NUM_18
#define BRIDGE_TWAI_TX_PIN  GPIO_NUM_6
#define BRIDGE_TWAI_RX_PIN  GPIO_NUM_7
```

- UART0 已被日志/控制台占用，故选用 UART1。
- GPIO6/7 为常见可用 IO，但需确认是否与你板子上的 SPI Flash / PSRAM / 其他外设冲突。
- **需要你按实际飞线修改 `bridge_config.h`。**

### 3. BLE 手柄协议依赖标准 HID，具体 Report Map 可能不同
- 当前实现按 **BLE HID Service (0x1812)** 扫描连接，并解析常见 Gamepad Report。
- 不同厂商手柄的 Report 长度/排布差异较大，当前默认解析逻辑为：
  - 12 字节及以上：前 8 字节为 4 个 int16 LE 轴值。
  - 8 字节：前 4 字节为 4 个 int8 轴值。
- 若该 Taobao 手柄不是标准 HID 或 Report 格式不同，需在 `bridge_ble_gamepad.c` 的 `gamepad_parse_report()` 中调整。
- 代码已打印原始 Report 到日志，方便调试时对照。

### 4. `sdkconfig` 手动修改可能不完整
- 为开启蓝牙，我直接在 `sdkconfig` 中插入了相关配置项。
- 部分依赖项可能仍由 Kconfig 在 `idf.py menuconfig` 时自动补全。
- **建议编译前运行一次 `idf.py menuconfig` 确认蓝牙选项已正确启用。**

---

## 四、下一步建议

1. **确认并修改引脚**：根据实际接线修改 `components/BRIDGE/bridge_config.h`。
2. **编译验证**：在 ESP-IDF 环境中执行 `idf.py fullclean && idf.py build`，修复编译错误。
3. **单独调试 UART**：先用串口助手确认 ESP32 能正确上报 `CMD_GAMEPAD` 帧。
4. **单独调试 CAN**：确认 `0x221` 帧能被 BUNKER 正确识别（可用 USB-CAN 分析仪抓包）。
5. **调试 BLE 手柄**：连接手柄后查看日志中的原始 Report，必要时调整 `gamepad_parse_report()`。
6. **上位机协议对接**：按第 1 节帧格式，在 Ubuntu 侧解析 `CMD_GAMEPAD` 并下发 `CMD_TWIST`。

---

## 五、待确认问题

1. 上位机串口接线是否使用 UART1 + GPIO17/18？
2. SN65HVD230 是否接在 GPIO6/7？
3. BLE 手柄广播名是否可修改为 `bridge_config.h` 中的 `BRIDGE_BLE_TARGET_NAME`？
4. 上位机侧 `geometry_msgs/Twist` 的 float 字节序是否与小端一致？

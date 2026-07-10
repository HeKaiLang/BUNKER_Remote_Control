/**
 ****************************************************************************************************
 * @file        bridge_config.h
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       BUNKER 遥控桥接全局配置
 ****************************************************************************************************
 * @attention
 *
 * 本文件集中所有可由用户修改的硬件引脚、协议参数和目标 BLE 设备信息。
 * 请根据实际接线修改后再编译。
 *
 ****************************************************************************************************
 */

#ifndef __BRIDGE_CONFIG_H
#define __BRIDGE_CONFIG_H

#include "driver/uart.h"
#include "driver/gpio.h"
#include "driver/twai.h"

/*========================================= 串口配置 =========================================*/
#define BRIDGE_UART_PORT                UART_NUM_1              /* 与上位机通信的 UART 端口，避免使用 UART0（日志/控制台） */
#define BRIDGE_UART_TX_PIN              GPIO_NUM_17             /* 上位机串口 TX 引脚 */
#define BRIDGE_UART_RX_PIN              GPIO_NUM_18             /* 上位机串口 RX 引脚 */
#define BRIDGE_UART_BAUDRATE            115200                  /* 上位机串口波特率 */
#define BRIDGE_UART_BUF_SIZE            1024                    /* UART 驱动缓冲区大小 */
#define BRIDGE_UART_EVENT_QUEUE_SIZE    16                      /* UART 事件队列长度 */

/*========================================= TWAI/CAN 配置 ==================================*/
#define BRIDGE_TWAI_TX_PIN              GPIO_NUM_6              /* SN65HVD230 TX 引脚 */
#define BRIDGE_TWAI_RX_PIN              GPIO_NUM_7              /* SN65HVD230 RX 引脚 */
#define BRIDGE_TWAI_BAUDRATE            500000                  /* BUNKER CAN 波特率 500K */
#define BRIDGE_TWAI_TX_QUEUE_LEN        5                       /* TWAI 发送队列长度 */
#define BRIDGE_TWAI_RX_QUEUE_LEN        5                       /* TWAI 接收队列长度 */

/*========================================= BUNKER 运动控制帧 ================================*/
#define BUNKER_CAN_CMD_ID               0x221                   /* 运动控制命令帧 ID */
#define BUNKER_CAN_CMD_DLC              8                       /* 数据长度 */
#define BUNKER_CAN_CMD_PERIOD_MS        20                      /* 发送周期 20ms */
#define BUNKER_VEL_SCALE                1000.0f                 /* 线速度缩放：0.001 m/s */
#define BUNKER_ANG_SCALE                1000.0f                 /* 角速度缩放：0.001 rad/s */

/*========================================= 串口帧协议配置 ===================================*/
#define BRIDGE_FRAME_SOF0               0xAA                    /* 帧头字节 0 */
#define BRIDGE_FRAME_SOF1               0x55                    /* 帧头字节 1 */

#define BRIDGE_CMD_GAMEPAD              0x01                    /* 手柄状态上报 */
#define BRIDGE_CMD_TWIST                0x02                    /* Twist 控制指令 */
#define BRIDGE_CMD_HEARTBEAT            0x03                    /* 心跳帧 */

#define BRIDGE_TWIST_TIMEOUT_MS         500                     /* Twist 接收超时时间，超时自动发零速 */

/*========================================= BLE 手柄配置 =====================================*/
#define BRIDGE_BLE_TARGET_NAME          "Gamepad"               /* 目标 BLE 手柄广播名，为空字符串 "" 时按 MAC 匹配 */
#define BRIDGE_BLE_USE_NAME_MATCH       1                       /* 1: 按名称匹配；0: 按 MAC 匹配 */
#define BRIDGE_BLE_TARGET_MAC           {0x00, 0x00, 0x00, 0x00, 0x00, 0x00}

#define BRIDGE_GAMEPAD_REPORT_LEN       8                       /* 期望的 HID report 长度 */
#define BRIDGE_GAMEPAD_DEADZONE         800                     /* 摇杆死区（int16 范围） */

/*========================================= 任务配置 =========================================*/
#define BRIDGE_UART_TASK_STACK          4096
#define BRIDGE_UART_TASK_PRIO           10
#define BRIDGE_CAN_TASK_STACK           4096
#define BRIDGE_CAN_TASK_PRIO            12
#define BRIDGE_BLE_TASK_STACK           8192
#define BRIDGE_BLE_TASK_PRIO            8

#endif

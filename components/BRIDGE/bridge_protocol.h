/**
 ****************************************************************************************************
 * @file        bridge_protocol.h
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       上位机串口通信协议层
 * @attention
 *
 * 帧格式：[SOF0][SOF1][LEN][CMD][PAYLOAD...][CRC8]
 * SOF0 = 0xAA, SOF1 = 0x55
 * LEN  = CMD + PAYLOAD + CRC8 的字节数
 * CRC8 = 对 LEN、CMD、PAYLOAD 计算 CRC-8/MAXIM (poly 0x31)
 *
 ****************************************************************************************************
 */

#ifndef __BRIDGE_PROTOCOL_H
#define __BRIDGE_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 手柄状态：映射为初始 Twist，供上位机仲裁 */
typedef struct __attribute__((packed)) {
    int16_t  lx;                /* 左摇杆 X */
    int16_t  ly;                /* 左摇杆 Y */
    int16_t  rx;                /* 右摇杆 X */
    int16_t  ry;                /* 右摇杆 Y */
    uint16_t buttons;           /* 按键位图 */
    uint8_t  dpad;              /* 方向键 */
} bridge_gamepad_state_t;

/* geometry_msgs/Twist 的内存镜像，默认小端 float */
typedef struct __attribute__((packed)) {
    float linear_x;
    float linear_y;
    float linear_z;
    float angular_x;
    float angular_y;
    float angular_z;
} bridge_twist_t;

/* 协议解析回调 */
typedef void (*bridge_protocol_callback_t)(uint8_t cmd, const uint8_t *payload, uint8_t len);

/**
 * @brief       计算 CRC8（MAXIM, poly = 0x31）
 * @param       data  数据指针
 * @param       len   数据长度
 * @retval      CRC8 值
 */
uint8_t bridge_crc8(const uint8_t *data, uint16_t len);

/**
 * @brief       打包一帧数据
 * @param       cmd      命令字
 * @param       payload  payload 指针
 * @param       plen     payload 长度
 * @param       out      输出缓冲区
 * @param       out_len  输出缓冲区大小
 * @retval      实际写入的字节数，0 表示失败
 */
uint16_t bridge_protocol_pack(uint8_t cmd, const uint8_t *payload, uint8_t plen,
                              uint8_t *out, uint16_t out_len);

/**
 * @brief       将手柄状态打包为 payload
 * @param       gp   手柄状态
 * @param       out  输出缓冲区，至少 sizeof(bridge_gamepad_state_t) 字节
 */
void bridge_protocol_pack_gamepad(const bridge_gamepad_state_t *gp, uint8_t *out);

/**
 * @brief       将 Twist 从 payload 解包
 * @param       in   输入 payload
 * @param       len  payload 长度
 * @param       tw   输出的 Twist
 * @retval      true 成功
 */
bool bridge_protocol_unpack_twist(const uint8_t *in, uint8_t len, bridge_twist_t *tw);

/**
 * @brief       初始化协议解析器
 * @param       cb  收到完整帧后的回调函数
 */
void bridge_protocol_init(bridge_protocol_callback_t cb);

/**
 * @brief       向解析器喂字节
 * @param       data  字节数据
 * @param       len   数据长度
 */
void bridge_protocol_feed(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif

/**
 ****************************************************************************************************
 * @file        bridge_can.h
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       BUNKER TWAI/CAN 驱动
 ****************************************************************************************************
 */

#ifndef __BRIDGE_CAN_H
#define __BRIDGE_CAN_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief       初始化 TWAI/CAN，配置为 500Kbps
 * @param       无
 * @retval      ESP_OK 成功
 */
esp_err_t bridge_can_init(void);

/**
 * @brief       发送 BUNKER 运动控制帧 0x221
 * @param       linear_x_mps   线速度 X（m/s）
 * @param       angular_z_rps  角速度 Z（rad/s）
 * @retval      ESP_OK 成功
 */
esp_err_t bridge_can_send_motion(float linear_x_mps, float angular_z_rps);

/**
 * @brief       发送零速控制帧（安全停止）
 * @param       无
 * @retval      ESP_OK 成功
 */
esp_err_t bridge_can_send_zero(void);

#ifdef __cplusplus
}
#endif

#endif

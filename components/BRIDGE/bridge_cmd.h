/**
 ****************************************************************************************************
 * @file        bridge_cmd.h
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       控制指令与状态管理
 ****************************************************************************************************
 */

#ifndef __BRIDGE_CMD_H
#define __BRIDGE_CMD_H

#include "bridge_protocol.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief       初始化控制状态与互斥量
 * @param       无
 * @retval      ESP_OK 成功
 */
esp_err_t bridge_cmd_init(void);

/**
 * @brief       更新手柄状态，并立即上报上位机
 * @param       gp  手柄状态
 * @retval      ESP_OK 成功
 */
esp_err_t bridge_cmd_update_gamepad(const bridge_gamepad_state_t *gp);

/**
 * @brief       更新上位机下发的 Twist 指令
 * @param       tw  Twist 指令
 * @retval      ESP_OK 成功
 */
esp_err_t bridge_cmd_update_twist(const bridge_twist_t *tw);

/**
 * @brief       获取当前 Twist 指令（CAN 任务调用）
 * @param       tw  输出
 * @retval      ESP_OK 成功；ESP_ERR_INVALID_STATE 表示 Twist 已超时
 */
esp_err_t bridge_cmd_get_twist(bridge_twist_t *tw);

/**
 * @brief       启动 CAN 周期发送任务
 * @param       无
 * @retval      ESP_OK 成功
 */
esp_err_t bridge_cmd_start_can_task(void);

#ifdef __cplusplus
}
#endif

#endif

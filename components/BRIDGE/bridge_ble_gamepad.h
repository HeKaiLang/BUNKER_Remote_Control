/**
 ****************************************************************************************************
 * @file        bridge_ble_gamepad.h
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       BLE HID 手柄主机
 ****************************************************************************************************
 */

#ifndef __BRIDGE_BLE_GAMEPAD_H
#define __BRIDGE_BLE_GAMEPAD_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief       初始化 BLE 控制器与 Bluedroid，注册 GATT/GAP 回调
 * @param       无
 * @retval      ESP_OK 成功
 */
esp_err_t bridge_ble_gamepad_init(void);

/**
 * @brief       启动 BLE 扫描，查找并连接目标手柄
 * @param       无
 * @retval      ESP_OK 成功
 */
esp_err_t bridge_ble_gamepad_start(void);

#ifdef __cplusplus
}
#endif

#endif

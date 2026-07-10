/**
 ****************************************************************************************************
 * @file        bridge_uart.h
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       上位机串口通信驱动
 ****************************************************************************************************
 */

#ifndef __BRIDGE_UART_H
#define __BRIDGE_UART_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief       初始化上位机串口，并启动接收任务
 * @param       无
 * @retval      ESP_OK 成功
 */
esp_err_t bridge_uart_init(void);

/**
 * @brief       通过串口发送一帧数据
 * @param       cmd      命令字
 * @param       payload  payload 指针
 * @param       plen     payload 长度
 * @retval      true 成功
 */
bool bridge_uart_send_frame(uint8_t cmd, const uint8_t *payload, uint8_t plen);

#ifdef __cplusplus
}
#endif

#endif

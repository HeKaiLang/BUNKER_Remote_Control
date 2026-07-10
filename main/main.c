/**
 ****************************************************************************************************
 * @file        main.c
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       BUNKER 遥控桥接主程序
 * @attention
 *
 * 功能：
 *  1. 连接 BLE HID 手柄，将摇杆/按键状态通过串口上报上位机等待仲裁。
 *  2. 接收上位机下发的 geometry_msgs/Twist 指令，通过 CAN/TWAI 驱动 BUNKER 底盘。
 *
 ****************************************************************************************************
 */

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "bridge_config.h"
#include "bridge_protocol.h"
#include "bridge_uart.h"
#include "bridge_can.h"
#include "bridge_ble_gamepad.h"
#include "bridge_cmd.h"

#define TAG             "MAIN"

/* 串口协议收到完整帧后的回调 */
static void protocol_frame_cb(uint8_t cmd, const uint8_t *payload, uint8_t len)
{
    if (cmd == BRIDGE_CMD_TWIST) {
        bridge_twist_t tw;
        if (bridge_protocol_unpack_twist(payload, len, &tw)) {
            bridge_cmd_update_twist(&tw);
        } else {
            ESP_LOGW(TAG, "invalid twist frame, len=%d", len);
        }
    } else if (cmd == BRIDGE_CMD_HEARTBEAT) {
        /* 心跳可用来续约 twist 有效期，当前由 get_twist 内部超时机制处理 */
        ESP_LOGD(TAG, "heartbeat received");
    }
}

void app_main(void)
{
    esp_err_t ret;

    /* 初始化 NVS（蓝牙需要） */
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "BUNKER remote control bridge start");

    /* 初始化控制状态与互斥量 */
    ESP_ERROR_CHECK(bridge_cmd_init());

    /* 初始化协议解析器 */
    bridge_protocol_init(protocol_frame_cb);

    /* 初始化串口 */
    ESP_ERROR_CHECK(bridge_uart_init());

    /* 初始化 CAN/TWAI */
    ESP_ERROR_CHECK(bridge_can_init());

    /* 启动 CAN 周期发送任务 */
    ESP_ERROR_CHECK(bridge_cmd_start_can_task());

    /* 初始化并启动 BLE 手柄扫描连接 */
    ESP_ERROR_CHECK(bridge_ble_gamepad_init());
    ESP_ERROR_CHECK(bridge_ble_gamepad_start());

    ESP_LOGI(TAG, "all modules initialized");

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

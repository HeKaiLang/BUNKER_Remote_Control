/**
 ****************************************************************************************************
 * @file        bridge_can.c
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       BUNKER TWAI/CAN 驱动实现
 ****************************************************************************************************
 */

#include <string.h>
#include "bridge_can.h"
#include "bridge_config.h"
#include "driver/twai.h"
#include "esp_log.h"

#define TAG             "BRIDGE_CAN"

esp_err_t bridge_can_init(void)
{
    twai_general_config_t g_config = TWAI_GENERAL_CONFIG_DEFAULT(
        BRIDGE_TWAI_TX_PIN, BRIDGE_TWAI_RX_PIN, TWAI_MODE_NORMAL);
    g_config.tx_queue_len = BRIDGE_TWAI_TX_QUEUE_LEN;
    g_config.rx_queue_len = BRIDGE_TWAI_RX_QUEUE_LEN;

    twai_timing_config_t t_config = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    esp_err_t ret = twai_driver_install(&g_config, &t_config, &f_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "twai_driver_install failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = twai_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "twai_start failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "CAN init ok: tx=%d rx=%d baud=%d", BRIDGE_TWAI_TX_PIN, BRIDGE_TWAI_RX_PIN, BRIDGE_TWAI_BAUDRATE);
    return ESP_OK;
}

esp_err_t bridge_can_send_motion(float linear_x_mps, float angular_z_rps)
{
    twai_message_t msg = {
        .identifier = BUNKER_CAN_CMD_ID,
        .extd = 0,
        .rtr = 0,
        .ss = 0,
        .self = 0,
        .dlc_non_comp = 0,
        .data_length_code = BUNKER_CAN_CMD_DLC,
    };
    memset(msg.data, 0, sizeof(msg.data));

    /* 限幅并转换为 int16（大端/MOTOROLA） */
    int16_t linear_i16 = (int16_t)(linear_x_mps * BUNKER_VEL_SCALE);
    int16_t angular_i16 = (int16_t)(angular_z_rps * BUNKER_ANG_SCALE);

    /* BUNKER 协议：byte[0] = 0x01 CAN 控制模式 */
    msg.data[0] = 0x01;
    msg.data[1] = (uint8_t)((linear_i16 >> 8) & 0xFF);
    msg.data[2] = (uint8_t)(linear_i16 & 0xFF);
    msg.data[3] = (uint8_t)((angular_i16 >> 8) & 0xFF);
    msg.data[4] = (uint8_t)(angular_i16 & 0xFF);
    msg.data[5] = 0x00;
    msg.data[6] = 0x00;
    msg.data[7] = 0x00;

    esp_err_t ret = twai_transmit(&msg, pdMS_TO_TICKS(100));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "twai_transmit failed: %s", esp_err_to_name(ret));
    }
    return ret;
}

esp_err_t bridge_can_send_zero(void)
{
    return bridge_can_send_motion(0.0f, 0.0f);
}

/**
 ****************************************************************************************************
 * @file        bridge_cmd.c
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       控制指令与状态管理实现
 ****************************************************************************************************
 */

#include <string.h>
#include "bridge_cmd.h"
#include "bridge_config.h"
#include "bridge_uart.h"
#include "bridge_can.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"

#define TAG             "BRIDGE_CMD"

typedef struct {
    bridge_gamepad_state_t gamepad;
    bridge_twist_t         twist;
    TickType_t             twist_tick;
    bool                   twist_valid;
    SemaphoreHandle_t      mutex;
} bridge_cmd_ctx_t;

static bridge_cmd_ctx_t s_ctx = {0};

esp_err_t bridge_cmd_init(void)
{
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_ctx.mutex = xSemaphoreCreateMutex();
    if (s_ctx.mutex == NULL) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t bridge_cmd_update_gamepad(const bridge_gamepad_state_t *gp)
{
    if (gp == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(s_ctx.mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        memcpy(&s_ctx.gamepad, gp, sizeof(bridge_gamepad_state_t));
        xSemaphoreGive(s_ctx.mutex);
    }

    /* 立即上报上位机 */
    uint8_t payload[sizeof(bridge_gamepad_state_t)];
    bridge_protocol_pack_gamepad(gp, payload);
    if (!bridge_uart_send_frame(BRIDGE_CMD_GAMEPAD, payload, sizeof(payload))) {
        ESP_LOGW(TAG, "gamepad frame send failed");
    }
    return ESP_OK;
}

esp_err_t bridge_cmd_update_twist(const bridge_twist_t *tw)
{
    if (tw == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(s_ctx.mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        memcpy(&s_ctx.twist, tw, sizeof(bridge_twist_t));
        s_ctx.twist_tick = xTaskGetTickCount();
        s_ctx.twist_valid = true;
        xSemaphoreGive(s_ctx.mutex);
    }
    return ESP_OK;
}

esp_err_t bridge_cmd_get_twist(bridge_twist_t *tw)
{
    if (tw == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret = ESP_OK;
    if (xSemaphoreTake(s_ctx.mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (s_ctx.twist_valid) {
            TickType_t now = xTaskGetTickCount();
            if ((now - s_ctx.twist_tick) > pdMS_TO_TICKS(BRIDGE_TWIST_TIMEOUT_MS)) {
                s_ctx.twist_valid = false;
                ret = ESP_ERR_INVALID_STATE;
            } else {
                memcpy(tw, &s_ctx.twist, sizeof(bridge_twist_t));
            }
        } else {
            ret = ESP_ERR_INVALID_STATE;
        }
        xSemaphoreGive(s_ctx.mutex);
    } else {
        ret = ESP_ERR_TIMEOUT;
    }
    return ret;
}

static void bridge_can_task(void *pvParameters)
{
    const TickType_t period = pdMS_TO_TICKS(BUNKER_CAN_CMD_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();
    bridge_twist_t tw;

    for (;;) {
        vTaskDelayUntil(&last_wake, period);

        esp_err_t ret = bridge_cmd_get_twist(&tw);
        if (ret == ESP_OK) {
            bridge_can_send_motion(tw.linear_x, tw.angular_z);
        } else {
            /* Twist 超时或无效，发送零速 */
            bridge_can_send_zero();
            if (ret == ESP_ERR_INVALID_STATE) {
                ESP_LOGD(TAG, "twist timeout, send zero");
            }
        }
    }
}

esp_err_t bridge_cmd_start_can_task(void)
{
    BaseType_t r = xTaskCreatePinnedToCore(bridge_can_task, "bridge_can",
                                           BRIDGE_CAN_TASK_STACK, NULL,
                                           BRIDGE_CAN_TASK_PRIO, NULL, tskNO_AFFINITY);
    if (r != pdPASS) {
        ESP_LOGE(TAG, "can task create failed");
        return ESP_FAIL;
    }
    return ESP_OK;
}

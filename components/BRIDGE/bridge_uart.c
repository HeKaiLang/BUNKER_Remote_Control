/**
 ****************************************************************************************************
 * @file        bridge_uart.c
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       上位机串口通信驱动实现
 ****************************************************************************************************
 */

#include <string.h>
#include "bridge_uart.h"
#include "bridge_config.h"
#include "bridge_protocol.h"
#include "bridge_cmd.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/uart.h"
#include "esp_log.h"

#define TAG             "BRIDGE_UART"

static QueueHandle_t s_uart_queue = NULL;

static void bridge_uart_rx_task(void *pvParameters)
{
    uint8_t data[BRIDGE_UART_BUF_SIZE];
    uart_event_t event;

    for (;;) {
        if (xQueueReceive(s_uart_queue, &event, portMAX_DELAY)) {
            if (event.type == UART_DATA) {
                int len = uart_read_bytes(BRIDGE_UART_PORT, data, event.size, pdMS_TO_TICKS(100));
                if (len > 0) {
                    bridge_protocol_feed(data, len);
                }
            } else if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL) {
                uart_flush_input(BRIDGE_UART_PORT);
                xQueueReset(s_uart_queue);
                ESP_LOGW(TAG, "UART overflow, flushed");
            }
        }
    }
}

esp_err_t bridge_uart_init(void)
{
    uart_config_t uart_cfg = {
        .baud_rate = BRIDGE_UART_BAUDRATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t ret = uart_param_config(BRIDGE_UART_PORT, &uart_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "uart_param_config failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = uart_set_pin(BRIDGE_UART_PORT, BRIDGE_UART_TX_PIN, BRIDGE_UART_RX_PIN,
                       UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "uart_set_pin failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = uart_driver_install(BRIDGE_UART_PORT, BRIDGE_UART_BUF_SIZE * 2, BRIDGE_UART_BUF_SIZE * 2,
                              BRIDGE_UART_EVENT_QUEUE_SIZE, &s_uart_queue, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "uart_driver_install failed: %s", esp_err_to_name(ret));
        return ret;
    }

    BaseType_t r = xTaskCreatePinnedToCore(bridge_uart_rx_task, "bridge_uart_rx",
                                           BRIDGE_UART_TASK_STACK, NULL,
                                           BRIDGE_UART_TASK_PRIO, NULL, tskNO_AFFINITY);
    if (r != pdPASS) {
        ESP_LOGE(TAG, "uart rx task create failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "UART init ok: tx=%d rx=%d baud=%d", BRIDGE_UART_TX_PIN, BRIDGE_UART_RX_PIN, BRIDGE_UART_BAUDRATE);
    return ESP_OK;
}

bool bridge_uart_send_frame(uint8_t cmd, const uint8_t *payload, uint8_t plen)
{
    uint8_t frame[64];
    uint16_t frame_len = bridge_protocol_pack(cmd, payload, plen, frame, sizeof(frame));
    if (frame_len == 0) {
        return false;
    }

    int written = uart_write_bytes(BRIDGE_UART_PORT, (const char *)frame, frame_len);
    return (written == frame_len);
}

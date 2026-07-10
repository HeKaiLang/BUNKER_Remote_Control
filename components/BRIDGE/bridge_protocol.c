/**
 ****************************************************************************************************
 * @file        bridge_protocol.c
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       上位机串口通信协议层实现
 ****************************************************************************************************
 */

#include <string.h>
#include "bridge_protocol.h"
#include "bridge_config.h"
#include "esp_log.h"

#define TAG                 "BRIDGE_PROTOCOL"
#define PROTOCOL_BUF_SIZE   256

typedef enum {
    STATE_WAIT_SOF0,
    STATE_WAIT_SOF1,
    STATE_WAIT_LEN,
    STATE_WAIT_DATA,
    STATE_WAIT_CRC
} protocol_state_t;

typedef struct {
    protocol_state_t state;
    uint8_t buf[PROTOCOL_BUF_SIZE];
    uint16_t idx;
    uint16_t len;
    bridge_protocol_callback_t callback;
} protocol_ctx_t;

static protocol_ctx_t s_ctx = {0};

uint8_t bridge_crc8(const uint8_t *data, uint16_t len)
{
    uint8_t crc = 0x00;
    for (uint16_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t j = 0; j < 8; j++) {
            if (crc & 0x80) {
                crc = (crc << 1) ^ 0x31;
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

uint16_t bridge_protocol_pack(uint8_t cmd, const uint8_t *payload, uint8_t plen,
                              uint8_t *out, uint16_t out_len)
{
    if (out == NULL || out_len < (uint16_t)(4 + plen + 1)) {
        return 0;
    }

    out[0] = BRIDGE_FRAME_SOF0;
    out[1] = BRIDGE_FRAME_SOF1;
    out[2] = plen + 2;          /* LEN = CMD + PAYLOAD + CRC8 */
    out[3] = cmd;
    if (plen > 0 && payload != NULL) {
        memcpy(&out[4], payload, plen);
    }
    out[4 + plen] = bridge_crc8(&out[2], plen + 2);

    return 4 + plen + 1;
}

void bridge_protocol_pack_gamepad(const bridge_gamepad_state_t *gp, uint8_t *out)
{
    if (gp == NULL || out == NULL) {
        return;
    }
    memcpy(out, gp, sizeof(bridge_gamepad_state_t));
}

bool bridge_protocol_unpack_twist(const uint8_t *in, uint8_t len, bridge_twist_t *tw)
{
    if (in == NULL || tw == NULL || len != sizeof(bridge_twist_t)) {
        return false;
    }
    memcpy(tw, in, sizeof(bridge_twist_t));
    return true;
}

void bridge_protocol_init(bridge_protocol_callback_t cb)
{
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_ctx.callback = cb;
    s_ctx.state = STATE_WAIT_SOF0;
}

void bridge_protocol_feed(const uint8_t *data, uint16_t len)
{
    if (data == NULL || len == 0) {
        return;
    }

    for (uint16_t i = 0; i < len; i++) {
        uint8_t ch = data[i];

        switch (s_ctx.state) {
            case STATE_WAIT_SOF0:
                if (ch == BRIDGE_FRAME_SOF0) {
                    s_ctx.state = STATE_WAIT_SOF1;
                }
                break;

            case STATE_WAIT_SOF1:
                if (ch == BRIDGE_FRAME_SOF1) {
                    s_ctx.state = STATE_WAIT_LEN;
                } else {
                    s_ctx.state = (ch == BRIDGE_FRAME_SOF0) ? STATE_WAIT_SOF1 : STATE_WAIT_SOF0;
                }
                break;

            case STATE_WAIT_LEN:
                if (ch < 2) {
                    s_ctx.state = STATE_WAIT_SOF0;
                } else {
                    s_ctx.len = ch;
                    s_ctx.idx = 0;
                    s_ctx.state = STATE_WAIT_DATA;
                }
                break;

            case STATE_WAIT_DATA:
                s_ctx.buf[s_ctx.idx++] = ch;
                if (s_ctx.idx >= s_ctx.len) {
                    uint8_t crc_recv = s_ctx.buf[s_ctx.len - 1];
                    uint8_t crc_calc = bridge_crc8(s_ctx.buf, s_ctx.len - 1);
                    if (crc_recv == crc_calc) {
                        uint8_t cmd = s_ctx.buf[0];
                        uint8_t plen = s_ctx.len - 2;
                        if (s_ctx.callback != NULL) {
                            s_ctx.callback(cmd, plen > 0 ? &s_ctx.buf[1] : NULL, plen);
                        }
                    } else {
                        ESP_LOGW(TAG, "CRC error: recv=0x%02X calc=0x%02X", crc_recv, crc_calc);
                    }
                    s_ctx.state = STATE_WAIT_SOF0;
                }
                break;

            default:
                s_ctx.state = STATE_WAIT_SOF0;
                break;
        }
    }
}

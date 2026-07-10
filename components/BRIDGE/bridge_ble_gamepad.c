/**
 ****************************************************************************************************
 * @file        bridge_ble_gamepad.c
 * @author      BUNKER_remote_control
 * @version     V1.0
 * @date        2026-07-10
 * @brief       BLE HID 手柄主机实现
 * @attention
 *
 * 本模块实现 ESP32-S3 作为 BLE Central，扫描并连接 BLE HID 手柄，
 * 使能 Report 通知后解析摇杆/按键状态。
 * 若目标手柄不是标准 HID，请根据实际 HID Report Map 修改
 * gamepad_parse_report() 函数。
 *
 ****************************************************************************************************
 */

#include <string.h>
#include "bridge_ble_gamepad.h"
#include "bridge_config.h"
#include "bridge_cmd.h"
#include "bridge_protocol.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_gattc_api.h"
#include "esp_gatt_defs.h"
#include "esp_gatt_common_api.h"

#define TAG                     "BRIDGE_BLE"

#define PROFILE_NUM             1
#define PROFILE_A_APP_ID        0
#define INVALID_HANDLE          0xFFFF

/* HID 相关 UUID */
static const uint16_t hid_service_uuid     = 0x1812;
static const uint16_t report_uuid          = 0x2A4D;
static const uint16_t client_config_uuid   = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;

static const char remote_device_name[] = BRIDGE_BLE_TARGET_NAME;

static bool connect    = false;
static bool get_service = false;
static uint8_t gl_profile_tab[PROFILE_NUM] = {0};
static uint16_t gl_conn_id = 0;
static esp_bd_addr_t gl_remote_bda = {0};
static uint16_t hid_srv_start_hdl = 0;
static uint16_t hid_srv_end_hdl   = 0;
static uint16_t report_char_hdl   = INVALID_HANDLE;
static uint16_t report_ccc_hdl    = INVALID_HANDLE;

/* 扫描参数 */
static esp_ble_scan_params_t ble_scan_params = {
    .scan_type              = BLE_SCAN_TYPE_ACTIVE,
    .own_addr_type          = BLE_ADDR_TYPE_PUBLIC,
    .scan_filter_policy     = BLE_SCAN_FILTER_ALLOW_ALL,
    .scan_interval          = 0x50,
    .scan_window            = 0x30,
    .scan_duplicate         = BLE_SCAN_DUPLICATE_DISABLE
};

static void gamepad_parse_report(const uint8_t *report, uint16_t len)
{
    if (report == NULL || len == 0) {
        return;
    }

    /* 打印原始 report，便于调试不同手柄 */
    ESP_LOG_BUFFER_HEX(TAG, report, len);

    bridge_gamepad_state_t gp = {0};

    /* 默认解析逻辑：尝试兼容常见的 8/12/14 字节 HID gamepad report
     * 8字节：LX(LY) RX(RY) 为 int8，范围 [-128,127]，映射到 int16
     * 12字节及以上：前 8 字节为 4 个 int16 LE
     */
    if (len >= 12) {
        gp.lx = (int16_t)(report[0] | (report[1] << 8));
        gp.ly = (int16_t)(report[2] | (report[3] << 8));
        gp.rx = (int16_t)(report[4] | (report[5] << 8));
        gp.ry = (int16_t)(report[6] | (report[7] << 8));
        gp.buttons = (uint16_t)(report[8] | (report[9] << 8));
        gp.dpad = report[10];
    } else if (len >= 8) {
        gp.lx = (int16_t)((int8_t)report[0]) * 256;
        gp.ly = (int16_t)((int8_t)report[1]) * 256;
        gp.rx = (int16_t)((int8_t)report[2]) * 256;
        gp.ry = (int16_t)((int8_t)report[3]) * 256;
        gp.buttons = (uint16_t)(report[4] | (report[5] << 8));
        gp.dpad = report[6];
    } else {
        /* 太短，无法解析 */
        return;
    }

    /* 死区处理 */
    if (gp.lx > -BRIDGE_GAMEPAD_DEADZONE && gp.lx < BRIDGE_GAMEPAD_DEADZONE) gp.lx = 0;
    if (gp.ly > -BRIDGE_GAMEPAD_DEADZONE && gp.ly < BRIDGE_GAMEPAD_DEADZONE) gp.ly = 0;
    if (gp.rx > -BRIDGE_GAMEPAD_DEADZONE && gp.rx < BRIDGE_GAMEPAD_DEADZONE) gp.rx = 0;
    if (gp.ry > -BRIDGE_GAMEPAD_DEADZONE && gp.ry < BRIDGE_GAMEPAD_DEADZONE) gp.ry = 0;

    bridge_cmd_update_gamepad(&gp);
}

static void gattc_profile_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                                        esp_ble_gattc_cb_param_t *param)
{
    switch (event) {
        case ESP_GATTC_REG_EVT: {
            if (param->reg.status == ESP_GATT_OK) {
                gl_profile_tab[param->reg.app_id] = gattc_if;
                esp_err_t scan_ret = esp_ble_gap_set_scan_params(&ble_scan_params);
                if (scan_ret) {
                    ESP_LOGE(TAG, "set scan params error, error code = %x", scan_ret);
                }
            } else {
                ESP_LOGE(TAG, "reg app failed, app_id %04x, status %d", param->reg.app_id, param->reg.status);
            }
            break;
        }

        case ESP_GATTC_CONNECT_EVT: {
            ESP_LOGI(TAG, "connected, conn_id %d", param->connect.conn_id);
            gl_conn_id = param->connect.conn_id;
            memcpy(gl_remote_bda, param->connect.remote_bda, sizeof(esp_bd_addr_t));
            esp_ble_gattc_send_mtu_req(gattc_if, param->connect.conn_id);
            break;
        }

        case ESP_GATTC_OPEN_EVT: {
            if (param->open.status != ESP_GATT_OK) {
                ESP_LOGE(TAG, "open failed, status %d", param->open.status);
                connect = false;
            } else {
                ESP_LOGI(TAG, "open success");
            }
            break;
        }

        case ESP_GATTC_DIS_SRVC_CMPL_EVT: {
            if (param->dis_srvc_cmpl.status != ESP_GATT_OK) {
                ESP_LOGE(TAG, "discover service failed, status %d", param->dis_srvc_cmpl.status);
                break;
            }
            ESP_LOGI(TAG, "discover service complete conn_id %d", param->dis_srvc_cmpl.conn_id);
            esp_ble_gattc_search_service(gattc_if, param->dis_srvc_cmpl.conn_id, NULL);
            break;
        }

        case ESP_GATTC_SEARCH_RES_EVT: {
            esp_gatt_id_t *srvc_id = &param->search_res.srvc_id;
            if (srvc_id->uuid.len == ESP_UUID_LEN_16 &&
                srvc_id->uuid.uuid.uuid16 == hid_service_uuid) {
                get_service = true;
                hid_srv_start_hdl = param->search_res.start_handle;
                hid_srv_end_hdl   = param->search_res.end_handle;
                ESP_LOGI(TAG, "found HID service: start=0x%x end=0x%x",
                         hid_srv_start_hdl, hid_srv_end_hdl);
            }
            break;
        }

        case ESP_GATTC_SEARCH_CMPL_EVT: {
            if (get_service) {
                uint16_t count  = 0;
                esp_gatt_status_t status = esp_ble_gattc_get_attr_count(
                    gattc_if, gl_conn_id, ESP_GATT_DB_CHARACTERISTIC,
                    hid_srv_start_hdl, hid_srv_end_hdl, INVALID_HANDLE, &count);
                if (status != ESP_GATT_OK) {
                    ESP_LOGE(TAG, "get_attr_count error %d", status);
                    break;
                }

                if (count > 0) {
                    esp_gattc_char_elem_t *char_elem_result =
                        (esp_gattc_char_elem_t *)malloc(sizeof(esp_gattc_char_elem_t) * count);
                    if (char_elem_result == NULL) {
                        ESP_LOGE(TAG, "malloc char elem failed");
                        break;
                    }
                    esp_bt_uuid_t report_uuid_val = {
                        .len = ESP_UUID_LEN_16,
                        .uuid.uuid16 = report_uuid
                    };
                    status = esp_ble_gattc_get_char_by_uuid(
                        gattc_if, gl_conn_id, hid_srv_start_hdl, hid_srv_end_hdl,
                        report_uuid_val, char_elem_result, &count);
                    if (status == ESP_GATT_OK) {
                        /* 取第一个 input report */
                        for (int i = 0; i < count; i++) {
                            if (char_elem_result[i].properties & ESP_GATT_CHAR_PROP_BIT_NOTIFY) {
                                report_char_hdl = char_elem_result[i].char_handle;
                                ESP_LOGI(TAG, "found report char: hdl=0x%x prop=0x%x",
                                         report_char_hdl, char_elem_result[i].properties);
                                break;
                            }
                        }
                    }
                    free(char_elem_result);
                }

                if (report_char_hdl != INVALID_HANDLE) {
                    /* 查找 CCC descriptor */
                    uint16_t count_descr = 0;
                    status = esp_ble_gattc_get_attr_count(
                        gattc_if, gl_conn_id, ESP_GATT_DB_DESCRIPTOR,
                        hid_srv_start_hdl, hid_srv_end_hdl, report_char_hdl, &count_descr);
                    if (status == ESP_GATT_OK && count_descr > 0) {
                        esp_gattc_descr_elem_t *descr_result =
                            (esp_gattc_descr_elem_t *)malloc(sizeof(esp_gattc_descr_elem_t) * count_descr);
                        if (descr_result) {
                            esp_bt_uuid_t cccd_uuid_val = {
                                .len = ESP_UUID_LEN_16,
                                .uuid.uuid16 = client_config_uuid
                            };
                            status = esp_ble_gattc_get_descr_by_char_handle(
                                gattc_if, gl_conn_id, report_char_hdl,
                                cccd_uuid_val, descr_result, &count_descr);
                            if (status == ESP_GATT_OK) {
                                report_ccc_hdl = descr_result[0].handle;
                            }
                            free(descr_result);
                        }
                    }

                    /* 注册通知 */
                    esp_ble_gattc_register_for_notify(gattc_if, gl_remote_bda, report_char_hdl);
                }
            }
            break;
        }

        case ESP_GATTC_REG_FOR_NOTIFY_EVT: {
            if (param->reg_for_notify.status != ESP_GATT_OK) {
                ESP_LOGE(TAG, "reg notify failed, error status =%x", param->reg_for_notify.status);
            } else {
                if (report_ccc_hdl != INVALID_HANDLE) {
                    uint16_t notify_en = 1;
                    esp_ble_gattc_write_char_descr(
                        gattc_if, gl_conn_id, report_ccc_hdl,
                        sizeof(notify_en), (uint8_t *)&notify_en,
                        ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE);
                }
            }
            break;
        }

        case ESP_GATTC_NOTIFY_EVT: {
            if (param->notify.is_notify) {
                gamepad_parse_report(param->notify.value, param->notify.value_len);
            }
            break;
        }

        case ESP_GATTC_WRITE_DESCR_EVT: {
            if (param->write.status != ESP_GATT_OK) {
                ESP_LOGE(TAG, "write descr failed, status %x", param->write.status);
            } else {
                ESP_LOGI(TAG, "notify enabled, gamepad ready");
            }
            break;
        }

        case ESP_GATTC_DISCONNECT_EVT: {
            connect = false;
            get_service = false;
            report_char_hdl = INVALID_HANDLE;
            report_ccc_hdl  = INVALID_HANDLE;
            hid_srv_start_hdl = 0;
            hid_srv_end_hdl   = 0;
            ESP_LOGI(TAG, "disconnected, restart scan");
            esp_ble_gap_start_scanning(30);  /* 30 秒 */
            break;
        }

        default:
            break;
    }
}

static void esp_gap_cb(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
        case ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT: {
            ESP_LOGI(TAG, "scan params set, start scanning...");
            esp_ble_gap_start_scanning(30);
            break;
        }

        case ESP_GAP_BLE_SCAN_RESULT_EVT: {
            esp_ble_gap_cb_param_t *scan_result = param;
            if (scan_result->scan_rst.search_evt == ESP_GAP_SEARCH_INQ_RES_EVT) {
                bool match = false;

#if BRIDGE_BLE_USE_NAME_MATCH
                uint8_t *adv_name = NULL;
                uint8_t adv_name_len = 0;
                adv_name = esp_ble_resolve_adv_data(scan_result->scan_rst.ble_adv,
                                                    ESP_BLE_AD_TYPE_NAME_CMPL, &adv_name_len);
                if (adv_name != NULL && adv_name_len == strlen(remote_device_name) &&
                    memcmp(adv_name, remote_device_name, adv_name_len) == 0) {
                    match = true;
                }
#else
                if (memcmp(scan_result->scan_rst.bda, target_mac, sizeof(esp_bd_addr_t)) == 0) {
                    match = true;
                }
#endif

                if (match && !connect) {
                    connect = true;
                    ESP_LOGI(TAG, "found target, stop scan & connect");
                    esp_ble_gap_stop_scanning();
                    esp_ble_gattc_open(gl_profile_tab[PROFILE_A_APP_ID],
                                       scan_result->scan_rst.bda,
                                       scan_result->scan_rst.ble_addr_type, true);
                }
            } else if (scan_result->scan_rst.search_evt == ESP_GAP_SEARCH_INQ_CMPL_EVT) {
                if (!connect) {
                    ESP_LOGI(TAG, "scan completed, restart scanning");
                    esp_ble_gap_start_scanning(30);
                }
            }
            break;
        }

        case ESP_GAP_BLE_SCAN_STOP_COMPLETE_EVT: {
            if (param->scan_stop_cmpl.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGE(TAG, "scan stop failed, status %x", param->scan_stop_cmpl.status);
            } else {
                ESP_LOGI(TAG, "scan stopped");
            }
            break;
        }

        default:
            break;
    }
}

static void esp_gattc_cb(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                         esp_ble_gattc_cb_param_t *param)
{
    if (event == ESP_GATTC_REG_EVT) {
        if (param->reg.status == ESP_GATT_OK) {
            gl_profile_tab[param->reg.app_id] = gattc_if;
        } else {
            ESP_LOGE(TAG, "reg app failed, app_id %04x, status %d",
                     param->reg.app_id, param->reg.status);
            return;
        }
    }

    do {
        int idx;
        for (idx = 0; idx < PROFILE_NUM; idx++) {
            if (gattc_if == ESP_GATT_IF_NONE || gattc_if == gl_profile_tab[idx]) {
                gattc_profile_event_handler(event, gattc_if, param);
            }
        }
    } while (0);
}

esp_err_t bridge_ble_gamepad_init(void)
{
    esp_err_t ret;

    /* 初始化蓝牙控制器 */
    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ret = esp_bt_controller_init(&bt_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "bt controller init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "bt controller enable failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_bluedroid_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "bluedroid init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_bluedroid_enable();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "bluedroid enable failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_ble_gap_register_callback(esp_gap_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "gap register failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_ble_gattc_register_callback(esp_gattc_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "gattc register failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_ble_gattc_app_register(PROFILE_A_APP_ID);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "gattc app register failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 设置 MTU */
    esp_err_t local_mtu_ret = esp_ble_gatt_set_local_mtu(500);
    if (local_mtu_ret) {
        ESP_LOGE(TAG, "set local MTU failed, error code = %x", local_mtu_ret);
    }

    ESP_LOGI(TAG, "BLE gamepad init ok");
    return ESP_OK;
}

esp_err_t bridge_ble_gamepad_start(void)
{
    /* 扫描参数已在 GAP 回调设置完成时自动启动扫描，此处仅做状态打印 */
    ESP_LOGI(TAG, "BLE gamepad start scanning...");
    return ESP_OK;
}

#include "FreeRTOS.h"
#include "task.h"
#include "bluetooth.h"
#include "conn.h"
#include "gatt.h"
#include "hci_driver.h"
#include "btble_lib_api.h"
#include "bt_log.h"
#include <string.h>
#include "ui/heart_rate_ui.h"

#define TARGET_NAME      "Xiaomi Smart Band 9"
#define TARGET_ADDR      "ec:1d:26:e5:4e:18"   /* 小写 + 冒号 */
#define UUID_HRM_SVC     BT_UUID_DECLARE_16(0x180D)   /* Heart-Rate Service */
#define UUID_HRM_VAL     BT_UUID_DECLARE_16(0x2A37)   /* Measurement Char.  */

static struct bt_conn           *default_conn;
static struct bt_gatt_subscribe_params sub_params;
static struct bt_gatt_discover_params  disc_params;
static uint16_t                  hrm_start_hdl, hrm_end_hdl;   /* service 范围 */
static uint16_t hrm_ccc_handle;
static bool      hrm_svc_found;

static bool adv_name_cb(struct bt_data *d, void *n)
{
    if (d->type == BT_DATA_NAME_COMPLETE ||
        d->type == BT_DATA_NAME_SHORTENED) {
        size_t l = MIN(d->data_len, 31);
        memcpy(n, d->data, l);
        ((char *)n)[l] = '\0';
        return false;           /* 找到了名字 → 停止解析 */
    }
    return true;                /* 继续解析下一项 */
}


static u8_t hrm_notify_cb(struct bt_conn *conn,
                          struct bt_gatt_subscribe_params *params,
                          const void *data, u16_t len)
{
    if (!data || len < 2) return BT_GATT_ITER_CONTINUE;                /* 空包 */

    const uint8_t *p = data;
    uint8_t flags = p[0];
    uint16_t hr = (flags & 0x01) ? ((uint16_t)p[2] << 8 | p[1]) : p[1];

    printf("[HR] %u bpm  (%s contact)\r\n",
           hr,
           (flags & 0x06) ? "good" : "poor");

    hr_ui_update(hr);
    return BT_GATT_ITER_CONTINUE;
}

static uint8_t discover_func(struct bt_conn *conn,
                             const struct bt_gatt_attr *attr,
                             struct bt_gatt_discover_params *params)
{
    char uuid_str[40];
    int  err;

    /* ---------- A. 发现并打印【所有】主服务 ---------- */
    if (params->type == BT_GATT_DISCOVER_PRIMARY) {
        if (!attr) {                        /* 已列举完全部主服务 */
            if (hrm_svc_found) {
                /* 继续：在 HRM service 范围内找 characteristic */
                params->uuid         = NULL;
                params->start_handle = hrm_start_hdl;
                params->end_handle   = hrm_end_hdl;
                params->type         = BT_GATT_DISCOVER_CHARACTERISTIC;
                err = bt_gatt_discover(conn, params);
                if (err)
                    printf("Discover char failed (%d)\n", err);
            } else {
                printf("!! Heart-Rate service (0x180D) NOT found\n");
            }
            return BT_GATT_ITER_STOP;
        }

        const struct bt_gatt_service_val *svc = attr->user_data;
        bt_uuid_to_str(svc->uuid, uuid_str, sizeof uuid_str);
        printf("  [SERVICE] %s  start 0x%04X  end 0x%04X\r\n",
               uuid_str, attr->handle, svc->end_handle);

        /* 记下 HRM 服务的句柄范围，稍后再深入发现 */
        if (!bt_uuid_cmp(svc->uuid, UUID_HRM_SVC)) {
            hrm_svc_found = true;
            hrm_start_hdl = attr->handle + 1;
            hrm_end_hdl   = svc->end_handle;
        }
        return BT_GATT_ITER_CONTINUE;
    }

    /* ---------- B. 发现 Heart-Rate Measurement Characteristic ---------- */
    if (params->type == BT_GATT_DISCOVER_CHARACTERISTIC) {
        if (!attr) {          /* 整个 Service 的 Characteristic 已迭代完 */
            if (!hrm_ccc_handle)
                printf("!! HRM characteristic (0x2A37) NOT found\n");
            return BT_GATT_ITER_STOP;
        }

        const struct bt_gatt_chrc *chrc = attr->user_data;

        /* 打印一下看看都有哪些 Characteristic */
        char ch_uuid_str[40];
        bt_uuid_to_str(chrc->uuid, ch_uuid_str, sizeof ch_uuid_str);
        printf("    [CHRC] %s  decl 0x%04X  value 0x%04X  prop 0x%02X\n",
               ch_uuid_str, attr->handle, chrc->value_handle, chrc->properties);

        /* 找到 Heart-Rate Measurement (0x2A37) 才订阅 */
        if (!bt_uuid_cmp(chrc->uuid, UUID_HRM_VAL)) {
            hrm_ccc_handle          = chrc->value_handle + 1; /* value 后 +1 就是 CCCD */
            sub_params.value_handle = chrc->value_handle;
            sub_params.ccc_handle   = hrm_ccc_handle;
            sub_params.notify       = hrm_notify_cb;
            sub_params.value        = BT_GATT_CCC_NOTIFY;

            err = bt_gatt_subscribe(conn, &sub_params);
            if (err)
                printf("Subscribe failed (%d)\n", err);
            else
                printf("✓ HRM Notify subscribed, waiting data …\n");
        }

        return BT_GATT_ITER_STOP;
    }

    return BT_GATT_ITER_STOP;
}



static void device_found(const bt_addr_le_t *addr, int8_t rssi,
                         uint8_t type, struct net_buf_simple *ad)
{
    /* ---- 只解析一次广播，同时完成打印/判定 ---- */
    char addr_str[BT_ADDR_LE_STR_LEN];
    bt_addr_le_to_str(addr, addr_str, sizeof addr_str);

    /* 默认名字未知，先打印地址和 RSSI */
    char name[32] = "<unknown>";
    bt_data_parse(ad, adv_name_cb, name);   /* 第一次也是唯一一次解析 */

    // printf("==================================================\r\n");
    // printf("[SCAN] %-22s RSSI %3d  NAME \"%s\"\r\n",
    //        addr_str, rssi, name);

    if (default_conn)          /* 已有连接就什么也不做 */
        return;

    bool is_target = (!strncmp(name, TARGET_NAME, strlen(TARGET_NAME)) ||
                      !strcmp(addr_str, TARGET_ADDR));

    if (is_target) {
        printf("Found target, try connect …\r\n");
        bt_le_scan_stop();

        struct bt_conn *conn = bt_conn_create_le(
                                  addr, BT_LE_CONN_PARAM_DEFAULT);
        if (!conn)
            printf("Create conn failed\r\n");
    }
}

static void security_changed(struct bt_conn *conn, bt_security_t level,
                             enum bt_security_err err)
{
    if (err) {
        printf("Security failed (%d)\n", err);
        bt_conn_disconnect(conn, BT_HCI_ERR_AUTH_FAIL);
        return;
    }
    if (level < BT_SECURITY_L2)          /* 还没到加密级别，等等再说 */
        return;

    printf("✓ Link encrypted (level %d), start GATT discovery\n", level);

    hrm_svc_found   = false;           /* 重新开始一次完整的发现流程 */
    memset(&disc_params, 0, sizeof(disc_params));
    disc_params.func         = discover_func;
    disc_params.start_handle = 0x0001;
    disc_params.end_handle   = 0xFFFF;
    disc_params.type         = BT_GATT_DISCOVER_PRIMARY;
    disc_params.uuid         = UUID_HRM_SVC;
    disc_params.uuid         = NULL;          /* 枚举所有主服务 */

    bt_gatt_discover(conn, &disc_params);
}


static void connected(struct bt_conn *conn, uint8_t err)
{
    char addr[BT_ADDR_LE_STR_LEN];
    bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof addr);

    if (err) {
        printf("Failed to connect %s (err %u)\n", addr, err);
        bt_le_scan_start(BT_LE_SCAN_ACTIVE, device_found);
        return;
    }
    printf("Connected: %s\n", addr);
    default_conn = bt_conn_ref(conn);
    bt_conn_set_security(conn, BT_SECURITY_L2);
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
    char addr[BT_ADDR_LE_STR_LEN];
    bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof addr);
    printf("Disconnected: %s (reason 0x%02X)\n", addr, reason);

    if (default_conn) {
        bt_conn_unref(default_conn);
        default_conn = NULL;
    }
    hrm_ccc_handle = 0;
    bt_le_scan_start(BT_LE_SCAN_ACTIVE, device_found);
}

static struct bt_conn_cb conn_cb = {
    .connected    = connected,
    .disconnected = disconnected,
    .security_changed = security_changed,
};

static void bt_ready(int err)
{
    if (err) {
        printf("BLE init failed (%d)\n", err);
        return;
    }
    bt_conn_cb_register(&conn_cb);
    bt_le_scan_start(BT_LE_SCAN_ACTIVE, device_found);
    printf("BLE scanning...\n");
}

void ble_stack_task(void *arg)
{
    /* 控制器优先级给个高的 (Wi-Fi task 是 16) */
    btble_controller_init(configMAX_PRIORITIES - 1);
    hci_driver_init();
    bt_enable(bt_ready);
    vTaskDelete(NULL);
}

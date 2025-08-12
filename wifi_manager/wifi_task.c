#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
#include "mem.h"

#include <lwip/tcpip.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>

#include "bl_fw_api.h"
#include "wifi_mgmr_ext.h"
#include "wifi_mgmr.h"

#include "bflb_irq.h"
#include "bflb_uart.h"

#include "bl616_glb.h"
#include "rfparam_adapter.h"

#include "board.h"
#include "shell.h"

#include "log.h"

#include "wifi_manager/time_task.h"

#define WIFI_STACK_SIZE  (1536)
#define TASK_PRIORITY_FW (16)

#define WIFI_RECONNECT_INTERVAL_MS 5000
static TimerHandle_t wifi_reconnect_timer = NULL;


static TaskHandle_t wifi_fw_task;
volatile uint32_t wifi_state = 0;

static wifi_conf_t conf = {
    .country_code = "CN",
};

/* === 定时器回调 === */
static void wifi_reconnect_cb(TimerHandle_t xTimer)
{
    if (wifi_state == 0) {   /* 仍然离线就尝试 */
        int ret = wifi_sta_connect("wifi name", "password", //名称密码可以换成你自己的
                                   "0", "0", 0, 0, 0, 1);
        if (ret != 0) {
            LOG_E("[RETRY] wifi_sta_connect 失败，ret=%d\r\n", ret);
        } else {
            LOG_I("[RETRY] 重连已发起\r\n");
        }
    }
}

int wifi_start_firmware_task(void)
{
    LOG_I("Starting wifi ...\r\n");

    /* enable wifi clock */

    GLB_PER_Clock_UnGate(GLB_AHB_CLOCK_IP_WIFI_PHY | GLB_AHB_CLOCK_IP_WIFI_MAC_PHY | GLB_AHB_CLOCK_IP_WIFI_PLATFORM);
    GLB_AHB_MCU_Software_Reset(GLB_AHB_MCU_SW_WIFI);

    /* Enable wifi irq */

    extern void interrupt0_handler(void);
    bflb_irq_attach(WIFI_IRQn, (irq_callback)interrupt0_handler, NULL);
    bflb_irq_enable(WIFI_IRQn);

    /* 创建 5 秒自动重载定时器（先不启动） */
    wifi_reconnect_timer = xTimerCreate("wifi_rcn",pdMS_TO_TICKS(WIFI_RECONNECT_INTERVAL_MS), pdTRUE, NULL, wifi_reconnect_cb);
    if (wifi_reconnect_timer == NULL) {
    LOG_E("创建 wifi_reconnect_timer 失败\r\n");
    return -1;
    }

    xTaskCreate(wifi_main, (char *)"fw", WIFI_STACK_SIZE, NULL, TASK_PRIORITY_FW, &wifi_fw_task);

    return 0;
}


void wifi_event_handler(uint32_t code)
{
    switch (code) {
        case CODE_WIFI_ON_INIT_DONE: {
            LOG_I("[APP] [EVT] %s, CODE_WIFI_ON_INIT_DONE\r\n", __func__);
            wifi_mgmr_init(&conf);
        } break;
        case CODE_WIFI_ON_MGMR_DONE: {
            LOG_I("[APP] [EVT] %s, CODE_WIFI_ON_MGMR_DONE\r\n", __func__);
            int ret = wifi_sta_connect("wifi name", "password", "0", "0", 0, 0, 0, 1);
            if(ret != 0){
                LOG_E("[APP] [EVT] Auto connect wifi failed, ret = %d\r\n", ret);
            }
        } break;
        case CODE_WIFI_ON_SCAN_DONE: {
            LOG_I("[APP] [EVT] %s, CODE_WIFI_ON_SCAN_DONE\r\n", __func__);
            wifi_mgmr_sta_scanlist();
        } break;
        case CODE_WIFI_ON_CONNECTED: {
            LOG_I("[APP] [EVT] %s, CODE_WIFI_ON_CONNECTED\r\n", __func__);
            void mm_sec_keydump();
            mm_sec_keydump();
        } break;
        case CODE_WIFI_ON_GOT_IP: {
            wifi_state = 1;
            LOG_I("[APP] [EVT] %s, CODE_WIFI_ON_GOT_IP\r\n", __func__);
            LOG_I("[SYS] Memory left is %d Bytes\r\n", kfree_size());
            xTimerStop(wifi_reconnect_timer, 0);
            ntp_time_task_start(); 
        } break;
        case CODE_WIFI_ON_DISCONNECT: {
            wifi_state = 0;
            LOG_I("[APP] [EVT] %s, CODE_WIFI_ON_DISCONNECT\r\n", __func__);
            xTimerStart(wifi_reconnect_timer, 0);
        } break;
        case CODE_WIFI_ON_AP_STARTED: {
            LOG_I("[APP] [EVT] %s, CODE_WIFI_ON_AP_STARTED\r\n", __func__);
        } break;
        case CODE_WIFI_ON_AP_STOPPED: {
            LOG_I("[APP] [EVT] %s, CODE_WIFI_ON_AP_STOPPED\r\n", __func__);
        } break;
        case CODE_WIFI_ON_AP_STA_ADD: {
            LOG_I("[APP] [EVT] [AP] [ADD] %lld\r\n", xTaskGetTickCount());
        } break;
        case CODE_WIFI_ON_AP_STA_DEL: {
            LOG_I("[APP] [EVT] [AP] [DEL] %lld\r\n", xTaskGetTickCount());
        } break;
        default: {
            LOG_I("[APP] [EVT] Unknown code %u \r\n", code);
        }
    }
}

void wifi_manager_task(void *pvParameters)
{
    if (wifi_start_firmware_task() != 0) {
        LOG_E("wifi_start_firmware_task failed\r\n");
    }
    // 如果没有别的事情，这里就可以自杀
    vTaskDelete(NULL);
}
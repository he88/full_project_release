// 导入板级支持包
#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
#include "mem.h"

#include <lwip/tcpip.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>

#include "bflb_irq.h"
#include "bflb_uart.h"

#include "bl616_glb.h"
#include "rfparam_adapter.h"

#include "board.h"
#include "shell.h"

#define DBG_TAG "MAIN"
#include "log.h"

// 导入本工程的头文件
#include "include/check.h"
#include "wifi_manager/wifi_task.h"
#include "ui/lvgl_task.h"
#include "fatfs/fatfs_utils.h"
#include "audio/player/audio_play_task.h"
#include "llm_client/message_task.h"
#include "tts/tts_task.h"
#include "clock/alarm_task.h"
#include "ble/ble_hrm_client.h"

static struct bflb_device_s *uart0;

extern void shell_init_with_task(struct bflb_device_s *shell);
extern void wifi_manager_task(void *pvParameters);

#define INIT_STACK_SIZE     (512)
#define INIT_TASK_PRIORITY  (8)

static void system_init_task(void *pvParameters)
{
    
    // —— 统一创建各子模块任务 —— 
    xTaskCreate(wifi_manager_task,  "WIFI",  WIFI_STACK_SIZE,    NULL, WIFI_TASK_PRIORITY,   NULL);
    xTaskCreate(lvgl_task,          "LVGL",  LVGL_STACK_SIZE,    NULL, LVGL_TASK_PRIORITY,   NULL);
    xTaskCreate(audio_play_task,    "AUDIO_PLAY", AUDIO_PLAY_STACK_SIZE, NULL, AUDIO_PLAY_TASK_PRIORITY, NULL);
    xTaskCreate(message_task,       "MESSAGE", MESSAGE_TASK_STACK_SIZE, NULL, MESSAGE_TASK_PRIORITY,   NULL);
    xTaskCreate(tts_task,           "TTS",   TTS_TASK_STACK_SIZE, NULL, TTS_TASK_PRIORITY, NULL);
    xTaskCreate(alarm_task,         "ALARM", ALARM_TASK_STACK,   NULL, ALARM_TASK_PRIORITY,  NULL);
    // xTaskCreate(ble_stack_task,     "BLE",   512,  NULL, configMAX_PRIORITIES - 3,    NULL);

    // 全部启动完毕，自杀吧
    vTaskDelete(NULL);
}

int main(void){
    // 硬件、外设、Shell、RFParam……都在这里先初始化
    board_init();
    board_i2c0_gpio_init();
    filesystem_init();

    uart0 = bflb_device_get_by_name("uart0");
    shell_init_with_task(uart0);

    rfparam_init(0, NULL, 0);
    LOG_I("PHY RF init success!\r\n");

    // 把 TCP/IP 堆栈启动起来
    tcpip_init(NULL, NULL);
    
    xTaskCreate(system_init_task, "SYS_INIT", INIT_STACK_SIZE, NULL, INIT_TASK_PRIORITY, NULL);
    vTaskStartScheduler();
    for (;;);
}

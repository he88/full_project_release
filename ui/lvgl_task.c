#include "FreeRTOS.h"
#include "task.h"

#include "board.h"
#include "bflb_mtimer.h"

#include "lv_conf.h"
#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"  //这是显示光标的，其实用不上，但是放这吧
#include "log.h"

#include "fatfs/fatfs_utils.h"

#include "ui/lvgl_task.h"
#include "ui/main_ui.h"
#include "wifi_manager/wifi_task.h"      // 里面有 extern volatile uint32_t wifi_state;

/* 如果需要 LVGL 的日志输出，可以注册回调 */
static void lv_log_print_g_cb(const char *buf)
{
    printf("[LVGL] %s", buf);
}

void lvgl_task(void *pvParameters)
{
    /* 初始化 LVGL 日志输出(可选) */
    lv_log_register_print_cb(lv_log_print_g_cb);
    lv_init();
    /* 初始化显示驱动与屏幕缓冲 */
    lv_port_disp_init();
    lv_port_indev_init();
    /* 拿到当前屏幕对象 */
    lv_obj_t *scr = lv_scr_act();

    lv_obj_set_style_bg_color(scr, lv_color_make(0x00, 0x00, 0x00), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

    /* === 载图 === */
    lv_img_dsc_t *img_dsc = NULL;
    if (img_load("/sd/images/march_start.bin",
                 240, 320, &img_dsc) != FR_OK) {
        printf("图片加载失败，别怪我。\r\n");
    } else {
        LOG_I("图片加载成功！");
        lv_obj_t *img = lv_img_create(lv_scr_act());
        lv_img_set_src(img, img_dsc);
        lv_obj_align(img, LV_ALIGN_CENTER, 0, 0);
    }
    /* 立刻刷新一次界面 */
    lv_task_handler();
    printf("LVGL 初始界面已显示，等待 2 秒后切换主 UI。\r\n");
    
    vTaskDelay(pdMS_TO_TICKS(2000));  // 等两秒
    img_free(img_dsc);

    /* 主 UI -----------------------------------------------------------*/
    main_ui_create();
    lv_task_handler();

    /* 进入主循环 */
    while (1) {
        /* LVGL 的任务处理函数，每次循环都要调用 */
        lv_task_handler();

        /* 延时 5ms，减轻 CPU 占用 */
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}


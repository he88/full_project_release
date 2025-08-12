/* ui/main_ui.c -------------------------------------------------------*/
#include "lvgl.h"
#include "fatfs/fatfs_utils.h"
#include "bflb_rtc.h"
#include "FreeRTOS.h"
#include "wifi_manager/wifi_task.h"   /* extern volatile uint32_t wifi_state */
#include "main_ui.h"
#include "log.h"
#include "nightlight/nightlight_ui.h"
#include "ui/chat_ui.h"
#include "ui/dict_ui.h"
#include "clock/clock_ui.h"
#include <string.h>
#include <stdint.h>
#include <stdbool.h>


/* === 配置宏 === */
#define STATUS_BAR_H   30
#define BTN_ROWS       2
#define BTN_COLS       3
#define BTN_GAP        4
#define TIME_OFFSET_SEC 1          /* 整屏时间 +1 s */

static lv_obj_t *label_time;
static lv_obj_t *img_wifi;
static lv_img_dsc_t *wifi_img_dsc = NULL;
static lv_obj_t * btns[6]; /* 按钮数组，预留点击回调接口 */

/* -------- 走表基准 -------- */
static uint64_t base_sec      = 0;    /* NTP 校准时刻（秒）            */
static uint32_t start_tick    = 0;    /* FreeRTOS xTaskGetTickCount()  */
static int      last_min_shown = -1;  /* 上一次显示的分钟数            */
static bool     time_synced   = false;/* 已检测到 NTP -> RTC 完成?     */

static lv_timer_t *ui_update_timer = NULL;

/* ----------------- 工具函数 ----------------- */
/* === 按钮事件回调：把被点中的按钮涂绿，并打印序号 =============== */
static void btn_event_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;

    lv_obj_t * btn   = lv_event_get_target(e);
    uint32_t   idx   = (uint32_t)lv_event_get_user_data(e);   /* 0‒5 */

    /* 1) 先全部恢复成紫色 */
    for(int i = 0; i < 6; i++)
        lv_obj_set_style_bg_color(btns[i], lv_color_hex(0xB486DA), LV_PART_MAIN);

    /* 2) 点中的按钮改为绿色 */
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x3CB371), LV_PART_MAIN);

    if(idx==0){          /* nightlight */
        nightlight_ui_show();
        return;          /* 不再执行下面那堆变色打印 */
    }
    if(idx==1){               /* AI 对话 */
        chat_ui_show();
        return;
    }
    if(idx==2){               /* 语音词典 */
        dict_ui_show();
        return;
    }
    if(idx==3){               /* 智能时钟 */
        clock_ui_show();      /* NEW */
        return;
    }

    /* 3) 串口打印序号 */
    LOG_I("Button %u clicked\r\n", (unsigned)idx);
}

/* ----------------- 工具函数 ----------------- */
static void ui_update_cb(lv_timer_t *tm)
{
    /* -------- 1) 读取 RTC，看是否已被 NTP 校准 -------- */
    struct bflb_tm rtc_now;
    bflb_rtc_get_utc_time(&rtc_now);
    uint64_t rtc_sec_of_day =
        (uint64_t)rtc_now.tm_sec +
        (uint64_t)rtc_now.tm_min * 60 +
        (uint64_t)rtc_now.tm_hour * 3600;

    /* Newlib 把年份存在 1900 基准；2024 对应 124 */
    if (!time_synced && rtc_now.tm_year >= 124 /* 2024 */
        && rtc_sec_of_day) {
        base_sec   = rtc_sec_of_day + TIME_OFFSET_SEC;
        start_tick = xTaskGetTickCount();
        last_min_shown = -1;   /* 触发立刻刷新 */
        time_synced = true;
    }

    /* -------- 2) 用 tick 推算当前时间 -------- */
    uint32_t now_tick   = xTaskGetTickCount();
    uint64_t elapsed_s  = (now_tick - start_tick) / configTICK_RATE_HZ;
    uint64_t total_sec  = base_sec + elapsed_s;

    int min  = (total_sec / 60) % 60;
    int hour = (total_sec / 3600) % 24;

    if (min != last_min_shown) {
        last_min_shown = min;
        static char buf[6];
        snprintf(buf, sizeof buf, "%02d:%02d", hour, min);
        lv_label_set_text(label_time, buf);      /* 只显示 HH:MM */
    }

    /* Wi-Fi 图标显隐 */
    if (wifi_state == 1)
        lv_obj_clear_flag(img_wifi, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(img_wifi, LV_OBJ_FLAG_HIDDEN);
}

/* ----------------- 主界面创建 ----------------- */
void main_ui_create(void)
{
    /* 1) 若已有旧计时器，注销之，避免多个回调并存 */
    if (ui_update_timer) {
        lv_timer_del(ui_update_timer);
        ui_update_timer = NULL;
    }

    /* 2) 仅把显示相关状态复位；**不要**改 time_synced/base_sec */
    last_min_shown = -1;      /* 触发下一秒强制刷新 */

    /* 3) 新建一个干净的 screen */
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);
    lv_scr_load(scr);

    /* ------------- 顶部状态栏 ------------- */
    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_set_size(bar, 240, STATUS_BAR_H);
    lv_obj_set_style_bg_color(bar, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    /* 时间标签（居中） */
    label_time = lv_label_create(bar);
    lv_label_set_text(label_time, "--:--");
    lv_obj_set_style_text_color(label_time, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(label_time, LV_ALIGN_CENTER, 0, 0);

    /* Wi-Fi 图标（右上） */
    if (!wifi_img_dsc &&
        img_load("/sd/images/wifi.bin", 30, 30, &wifi_img_dsc) == FR_OK) {
        /* 第一次进入时把图片解码进内存 */
    }
    if (wifi_img_dsc) {
        img_wifi = lv_img_create(bar);
        lv_img_set_src(img_wifi, wifi_img_dsc);
        lv_obj_align(img_wifi, LV_ALIGN_TOP_RIGHT, 0, 0);
    }

    /* ------------- 功能按钮区 ------------- */
    const uint16_t btn_w = (240 - (BTN_COLS + 1) * BTN_GAP) / BTN_COLS;
    const uint16_t btn_h = (320 - STATUS_BAR_H - (BTN_ROWS + 1) * BTN_GAP) / BTN_ROWS;

    static const char *btn_txt[6] = { "小夜灯","AI对话","语音词典",
                                      "智能时钟","func5","func6" };

    for (int r = 0, i = 0; r < BTN_ROWS; ++r)
        for (int c = 0; c < BTN_COLS; ++c, ++i) {
            lv_obj_t *btn = lv_btn_create(scr);
            lv_obj_set_size(btn, btn_w, btn_h);
            lv_obj_set_style_bg_color(btn, lv_color_hex(0xB486DA), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_radius(btn, 4, LV_PART_MAIN);
            lv_obj_align(btn, LV_ALIGN_TOP_LEFT,
                         BTN_GAP + c * (btn_w + BTN_GAP),
                         STATUS_BAR_H + BTN_GAP + r * (btn_h + BTN_GAP));

            lv_obj_add_event_cb(btn, btn_event_cb, LV_EVENT_CLICKED,
                                (void *)(uintptr_t)i);

            lv_obj_t *lbl = lv_label_create(btn);
            lv_label_set_text(lbl, btn_txt[i]);
            lv_obj_set_style_text_color(lbl, lv_color_black(), LV_PART_MAIN);
            lv_obj_center(lbl);
            btns[i] = btn;
        }

    /* 4) 新建 1 s 定时器，并保存句柄 */
    ui_update_timer = lv_timer_create(ui_update_cb, 1000, NULL);

    /* 5) 立刻刷新一次，抹掉 “--:--” */
    ui_update_cb(NULL);
}

uint64_t main_ui_get_now_sec(void)
{
    /* base_sec 已含 TIME_OFFSET_SEC */
    uint32_t now_tick = xTaskGetTickCount();
    return base_sec + (now_tick - start_tick) / configTICK_RATE_HZ;
}
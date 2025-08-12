#include "FreeRTOS.h"
#include "lvgl.h"
#include "clock_ui.h"
#include "alarm_ui.h"
#include "stopwatch_ui.h"
#include "countdown_ui.h"
#include "ui/main_ui.h"
#include "fatfs/fatfs_utils.h"
#include "bflb_rtc.h"
#include <stdio.h>

#define BTN_W  70
#define BTN_H  40
#define TOP_H  40

static lv_obj_t *label_time;
static lv_timer_t *tick;
static bool active = false;
static lv_img_dsc_t *left_icon = NULL;

static void update_cb(lv_timer_t *t)
{
    LV_UNUSED(t);
    uint64_t sec = main_ui_get_now_sec();      /* ← 与主界面同源 */
    uint32_t s =  sec        % 60;
    uint32_t m = (sec/60)    % 60;
    uint32_t h = (sec/3600)  % 24;
    static char buf[9];
    sprintf(buf,"%02u:%02u:%02u",h,m,s);
    lv_label_set_text(label_time, buf);
}

/* ← 返回 */
static void back_cb(lv_event_t *e)
{
    /* 1. 先停刷新定时器，再清空指针 */
    if (tick) { lv_timer_del(tick); tick = NULL; }

    active = false;          /* 2. 放行 clock_ui_show() 的下一次创建 */
    main_ui_create();        /* 3. 返回主界面 */
}

static void btn_cb(lv_event_t *e)
{
    uint32_t id = (uint32_t)lv_event_get_user_data(e);
    /* —— 离开时钟主界面前，先自残 —— */
    if (tick) { lv_timer_del(tick); tick = NULL; }  /* 与 back_cb 同规矩 */
    active = false;              /* !!! 关键：放行下次 clock_ui_show() */

    switch (id) {
        case 0: alarm_ui_show();     break;
        case 1: stopwatch_ui_show(); break;
        case 2: countdown_ui_show(); break;
    }
}

void clock_ui_show(void)
{
    if(active) return;
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x222222), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);
    lv_scr_load(scr);

    /* ← 图标 */
    if(!left_icon)
        img_load("/sd/images/left.bin",30,30,&left_icon);
    lv_obj_t *img = lv_img_create(scr);
    lv_img_set_src(img,left_icon);
    lv_obj_add_flag(img,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(img,back_cb,LV_EVENT_CLICKED,NULL);
    /* -------- 时钟大字 -------- */
    label_time = lv_label_create(scr);
    lv_obj_set_style_text_font(label_time,&lv_font_montserrat_28,0);
    lv_obj_set_style_text_color(label_time,lv_color_white(),0);
    lv_obj_align(label_time, LV_ALIGN_TOP_MID,0,5);

    /* 三按钮 */
    static const char *capt[3]={"闹钟","计时器","倒计时"};
    for(int i=0;i<3;i++){
        lv_obj_t *b=lv_btn_create(scr);
        lv_obj_set_size(b,BTN_W,BTN_H);
        lv_obj_align(b,LV_ALIGN_TOP_MID,
                     (i-1)* (BTN_W+10), TOP_H);
        /* -------- 添加可见样式 -------- */
        lv_obj_set_style_radius      (b, 6, 0);
        lv_obj_set_style_bg_color    (b, lv_color_hex(0xB486DA), 0); /*淡紫*/
        lv_obj_set_style_bg_opa      (b, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_grad_dir (b, LV_GRAD_DIR_NONE, 0);

        lv_obj_add_event_cb(b,btn_cb,LV_EVENT_CLICKED,(void*)(uintptr_t)i);
        lv_obj_t *l=lv_label_create(b);
        lv_label_set_text(l,capt[i]);
        lv_obj_set_style_text_color(l, lv_color_black(), 0);
        lv_obj_center(l);
    }

    /* 直接用 RTC → 200 ms 刷新 */
    update_cb(NULL);
    tick = lv_timer_create(update_cb, 200, NULL);
    active = true;
}
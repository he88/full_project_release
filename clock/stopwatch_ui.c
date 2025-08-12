#include "lvgl.h"
#include "stopwatch_ui.h"
#include "clock_ui.h"
#include "ui/main_ui.h"
#include "fatfs/fatfs_utils.h"
#include <stdio.h>

static lv_obj_t *label_time,*btn;
static lv_timer_t *tick;
static bool     running=false,active=false;
static uint32_t base_tick=0;     /* 本轮开始时的 lv_tick_get() 值   */
static uint32_t elapsed_ms=0;    /* 已累计的毫秒，停止后保持不变   */
static lv_img_dsc_t *left_icon = NULL;

static void back_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if(tick){ lv_timer_del(tick); tick=NULL; }
    active = false;
    clock_ui_show();
}

static void btn_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if(!running){
        /* —— 开始 —— */
        running = true;
        elapsed_ms = 0;
        base_tick  = lv_tick_get();
        lv_obj_set_style_bg_color(btn,lv_palette_main(LV_PALETTE_RED),0);
        lv_label_set_text(lv_obj_get_child(btn,0),"结束");
    }else{
        running=false;
        lv_obj_set_style_bg_color(btn,lv_palette_main(LV_PALETTE_GREEN),0);
        lv_label_set_text(lv_obj_get_child(btn,0),"开始");
    }
}

static void tick_cb(lv_timer_t *t)
{
    LV_UNUSED(t);
    if(running){
        elapsed_ms = lv_tick_get() - base_tick;   /* 仅在运行时累加 */
    }

    uint32_t cs = (elapsed_ms/10)%100;
    uint32_t s  = (elapsed_ms/1000)%60;
    uint32_t m  =  elapsed_ms/60000;
    static char buf[12];
    sprintf(buf,"%02u:%02u:%02u",m,s,cs);
    lv_label_set_text(label_time,buf);
}

void stopwatch_ui_show(void)
{
    if(active) return;
    lv_obj_t *scr=lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr,lv_color_hex(0xADD8E6),0);
    lv_obj_set_style_bg_opa(scr,LV_OPA_COVER,0);
    lv_scr_load(scr);

    /* ← */
    if(!left_icon)
        img_load("/sd/images/left.bin",30,30,&left_icon);
    lv_obj_t *img=lv_img_create(scr); lv_img_set_src(img,left_icon);
    lv_obj_align(img, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_add_flag(img,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(img,back_cb,LV_EVENT_CLICKED,NULL);

    /* time label */
    label_time = lv_label_create(scr);
    lv_obj_set_style_text_font(label_time,&lv_font_montserrat_32,0);
    lv_obj_align(label_time,LV_ALIGN_CENTER,0,-40);
    lv_label_set_text(label_time,"00:00:00");

    /* button */
    btn = lv_btn_create(scr);
    lv_obj_set_size(btn,80,80);
    lv_obj_set_style_radius(btn,40,0);
    lv_obj_align(btn,LV_ALIGN_CENTER,0,40);
    lv_obj_set_style_bg_color(btn,lv_palette_main(LV_PALETTE_GREEN),0);
    lv_obj_add_event_cb(btn,btn_cb,LV_EVENT_CLICKED,NULL);
    lv_obj_t *lbl=lv_label_create(btn);
    lv_label_set_text(lbl,"开始");
    lv_obj_center(lbl);

    tick = lv_timer_create(tick_cb, 50, NULL);
    active=true; running=false;
    lv_obj_move_foreground(img);
}
/* ui/alarm_ui.c —— 新版闹钟界面（中文字体/容器/弹窗修正） ------------*/
#include "lvgl.h"
#include "alarm_ui.h"
#include "clock/alarm_task.h"
#include "clock/alarm_edit_ui.h"   /* ← 新编辑界面 */
#include "clock_ui.h"
#include "ui/main_ui.h"
#include "fatfs/fatfs_utils.h"
#include "log.h"

#define TOP_TXT_Y   80
#define ITEM_W      220
#define ITEM_H       56
#define ITEM_GAP      8
#define LEFT_PAD     12

extern const lv_font_t sc_16_small;

static lv_obj_t *scr_alarm;
static lv_obj_t *label_info;
static lv_timer_t *ui_tmr;         /* 30 s 刷新一次 */
static bool active=false;
static lv_img_dsc_t *left_icon=NULL;

/* 每个闹钟小卡片的句柄 */
typedef struct {
    lv_obj_t *cont;
    lv_obj_t *lbl_time;
    lv_obj_t *lbl_desc;
    lv_obj_t *circle;      /* 右侧圆形指示灯 */
} item_t;
static item_t items[3];

/* ---------- 工具：刷新单卡片 ---------- */
static void refresh_item(uint8_t idx)
{
    alarm_t *a=&g_alarms[idx];
    item_t  *it=&items[idx];

    /* 时间文本 */
    char buf[6]; sprintf(buf,"%02u:%02u",a->hour,a->minute);
    lv_label_set_text(it->lbl_time, buf);

    /* 描述文本 */
    static const char *desc_str[3]={"只响一次","仅工作日","仅周末"};
    lv_label_set_text(it->lbl_desc, desc_str[a->type]);

    /* 圆形样式 */
    lv_color_t on_clr  = lv_color_hex(0x3CB371);
    lv_color_t off_bd  = lv_color_black();
    if(a->enabled){
        lv_obj_set_style_bg_color(it->circle,on_clr,LV_PART_MAIN);
        lv_obj_set_style_bg_opa  (it->circle,LV_OPA_COVER,LV_PART_MAIN);
    }else{
        lv_obj_set_style_bg_opa  (it->circle,LV_OPA_TRANSP,LV_PART_MAIN);
    }
    lv_obj_set_style_border_color(it->circle, off_bd, LV_PART_MAIN);
    lv_obj_set_style_border_width(it->circle, 2, LV_PART_MAIN);

    /* 卡片底色 */
    lv_color_t bg = a->enabled ? lv_color_hex(0x3CB371)  /* 绿 */
                               : lv_color_hex(0x777777); /* 灰 */
    lv_obj_set_style_bg_color(it->cont, bg, LV_PART_MAIN);
    lv_obj_set_style_bg_opa  (it->cont, LV_OPA_COVER  , LV_PART_MAIN);
}

/* ---------- 顶部提示 ---------- */
static void refresh_top(void)
{
    int32_t d = alarm_next_delta_sec();
    if(d<0){
        lv_label_set_text(label_info,"当前没有闹钟");
    }else{
        uint32_t h = d/3600, m=(d/60)%60;
        char buf[32]; sprintf(buf,"%u时%u分钟后响铃",h,m);
        lv_label_set_text(label_info,buf);
    }
}

/* ---------- Switch 回调 ---------- */
static void circle_cb(lv_event_t *e)
{
    uint8_t idx = (uintptr_t)lv_event_get_user_data(e);
    g_alarms[idx].enabled = !g_alarms[idx].enabled;   /* 直接翻转 */
    g_alarms[idx].triggered = false;
    refresh_item(idx);
    refresh_top();
}

/* ---------- 弹窗 Roller ---------- */
typedef struct {
    lv_obj_t *mask;
    lv_obj_t *rol_h;
    lv_obj_t *rol_m;
    uint8_t   idx;
} roller_ctx_t;

static void item_click_cb(lv_event_t *e)
{
    uint8_t idx = (uintptr_t)lv_event_get_user_data(e);
    alarm_t *a  = &g_alarms[idx];

    alarm_edit_ui_show(idx);
    LV_UNUSED(a);
}

/* ---------- 定时刷新顶部 ---------- */
static void ui_tmr_cb(lv_timer_t *t){ LV_UNUSED(t); refresh_top(); }

/* ---------- ← 返回 ---------- */
static void back_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if(ui_tmr){ lv_timer_del(ui_tmr); ui_tmr=NULL; }
    active=false;
    clock_ui_show();
}

/* ---------- 主入口 ---------- */
void alarm_ui_show(void)
{
    if(active) return;

    /* screen */
    scr_alarm = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr_alarm, lv_color_hex(0xADD8E6), 0);
    lv_obj_set_style_bg_opa(scr_alarm  , LV_OPA_COVER, 0);
    lv_scr_load(scr_alarm);

    /* ← 图标 */
    if(!left_icon) img_load("/sd/images/left.bin",30,30,&left_icon);
    lv_obj_t *img = lv_img_create(scr_alarm); lv_img_set_src(img,left_icon);
    lv_obj_align(img, LV_ALIGN_TOP_LEFT,0,0);
    lv_obj_add_flag(img,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(img,back_cb,LV_EVENT_CLICKED,NULL);

    /* 顶部提示文字 */
    label_info = lv_label_create(scr_alarm);
    lv_obj_set_style_text_font(label_info,&sc_16_small,0);
    lv_obj_align(label_info,LV_ALIGN_TOP_MID,0,TOP_TXT_Y);
    refresh_top();

    /* 三行卡片 */
    for(int i=0;i<3;i++){
        item_t *it=&items[i];

        it->cont = lv_obj_create(scr_alarm);
        lv_obj_set_size(it->cont, ITEM_W, ITEM_H);
        lv_obj_set_style_radius(it->cont,6,0);
        lv_obj_align(it->cont,LV_ALIGN_TOP_MID,0,
            TOP_TXT_Y+40 + i*(ITEM_H+ITEM_GAP));
        lv_obj_add_event_cb(it->cont,item_click_cb,LV_EVENT_CLICKED,(void*)(uintptr_t)i);

        /* 时间 */
        it->lbl_time = lv_label_create(it->cont);
        lv_obj_set_style_text_font(it->lbl_time,&sc_16_small,0);
        lv_obj_align(it->lbl_time,LV_ALIGN_LEFT_MID,LEFT_PAD,-12);

        /* 描述 */
        it->lbl_desc = lv_label_create(it->cont);
        lv_obj_set_style_text_font(it->lbl_desc,&sc_16_small,0);
        lv_obj_align(it->lbl_desc,LV_ALIGN_LEFT_MID,LEFT_PAD,12);

        /* 圆形指示灯（可点）*/
        uint16_t d = ITEM_H*8/10;
        it->circle = lv_obj_create(it->cont);
        lv_obj_set_size(it->circle,d,d);
        lv_obj_set_style_radius(it->circle,d/2,LV_PART_MAIN);
        lv_obj_align(it->circle,LV_ALIGN_RIGHT_MID,-LEFT_PAD,0);
        lv_obj_add_flag (it->circle, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(it->circle, circle_cb, LV_EVENT_CLICKED,(void*)(uintptr_t)i);

        refresh_item(i);
    }

    ui_tmr = lv_timer_create(ui_tmr_cb,30000,NULL);
    active=true;
    lv_obj_move_foreground(img);
}

void alarm_ui_reset_active(void){ active = false; }
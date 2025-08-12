#include "lvgl.h"
#include "countdown_ui.h"
#include "clock_ui.h"
#include "audio/audio_utils.h"
#include "ui/main_ui.h"
#include "fatfs/fatfs_utils.h"
#include <stdio.h>

static lv_obj_t *roller_h,*roller_m,*roller_s;
static lv_obj_t *label_btn;
static lv_timer_t *tick;
static int hh=0,mm=1,ss=0;
static bool running=false,active=false;
static lv_img_dsc_t *left_icon = NULL;
static lv_obj_t     *scr_cnt;          /* 倒计时主 screen 句柄 */
static lv_timer_t   *flash_tmr = NULL;
static uint8_t       flash_cnt = 0;

static lv_style_t style_sel;
static bool style_init = false;

static void play_wav_cb(void *unused)
{
    LV_UNUSED(unused);
    audio_play_wav_async("/sd/audio/timeup.wav");
}

static int total_sec(void){ return hh*3600+mm*60+ss; }

static void update_left(void)
{
    static char buf[9];
    sprintf(buf,"%02d:%02d:%02d",hh,mm,ss);
    lv_roller_set_selected(roller_h,hh,LV_ANIM_OFF);
    lv_roller_set_selected(roller_m,mm,LV_ANIM_OFF);
    lv_roller_set_selected(roller_s,ss,LV_ANIM_OFF);
}

/* ---------- 红蓝闪 2 s（4 次） ---------- */
static void flash_cb(lv_timer_t *tm)
{
    LV_UNUSED(tm);
    static bool red = true;
    lv_obj_set_style_bg_color(scr_cnt,
        red ? lv_color_hex(0xFF0000) : lv_color_hex(0x0000FF),
        LV_PART_MAIN);
    red = !red;
    if(++flash_cnt >= 4){                    /* 500 ms ×4 = 2 s */
        lv_timer_del(flash_tmr); flash_tmr = NULL;
        lv_obj_set_style_bg_color(scr_cnt, lv_color_hex(0xADD8E6), LV_PART_MAIN);
    }
}


static void tick_cb(lv_timer_t *tm)
{
    LV_UNUSED(tm);
    if(!running) return;
    if(total_sec()==0){
        running=false;
        lv_label_set_text(label_btn,"开始");

        /* -------- 立即红蓝闪烁 -------- */
        flash_cnt = 0;
        lv_obj_set_style_bg_color(scr_cnt, lv_color_hex(0xFF0000), LV_PART_MAIN); /* 立刻红一次 */
        if(!flash_tmr)
            flash_tmr = lv_timer_create(flash_cb, 500, NULL);     /* 0.5 s 翻一次，共 4 次 */

        /* -------- 异步开启音频，避免阻塞 UI -------- */
        lv_async_call(play_wav_cb, NULL);
        return;
    }

    int t=total_sec()-1;
    hh=t/3600; mm=(t/60)%60; ss=t%60;
    update_left();
}

static void roller_cb(lv_event_t *e)
{
    hh=lv_roller_get_selected(roller_h);
    mm=lv_roller_get_selected(roller_m);
    ss=lv_roller_get_selected(roller_s);
}

static void btn_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if(!running){
        if(total_sec()==0) return;
        running=true;
        lv_label_set_text(label_btn,"暂停");
    }else{
        running=false;
        lv_label_set_text(label_btn,"开始");
    }
}

static void back_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if(tick){ lv_timer_del(tick); tick=NULL; }
    if(flash_tmr){ lv_timer_del(flash_tmr); flash_tmr=NULL; }
    active = false;
    clock_ui_show();
}



void countdown_ui_show(void)
{
    if(active) return;
    scr_cnt = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr_cnt,lv_color_hex(0xADD8E6),0);
    lv_obj_set_style_bg_opa(scr_cnt,LV_OPA_COVER,0);
    lv_scr_load(scr_cnt);

    /* ---------- 第一次进来时初始化“选中行”风格 ---------- */
    if(!style_init){
        lv_style_init(&style_sel);
        lv_style_set_bg_color (&style_sel, lv_color_hex(0xB486DA));   /* 淡紫 */
        lv_style_set_bg_opa   (&style_sel, LV_OPA_COVER);
        lv_style_set_text_color(&style_sel, lv_color_black());
        lv_style_set_pad_left (&style_sel, 0);    /* ↓ 去掉水平内边距 */
        lv_style_set_pad_right(&style_sel, 0);
        lv_style_set_pad_top  (&style_sel, 0);    /* ↑ optional，不影响宽度 */
        lv_style_set_pad_bottom(&style_sel,0);
        style_init = true;
    }

    /* ← */
    if(!left_icon)
        img_load("/sd/images/left.bin",30,30,&left_icon);
    lv_obj_t *img=lv_img_create(scr_cnt); lv_img_set_src(img,left_icon);
    lv_obj_align(img, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_add_flag(img,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(img,back_cb,LV_EVENT_CLICKED,NULL);

    /* 3 rollers */
    roller_h=lv_roller_create(scr_cnt);
    lv_obj_add_style(roller_h, &style_sel, LV_PART_SELECTED);   /* ← 挂风格 */
    lv_roller_set_options(roller_h,
        "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n"
        "13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23",LV_ROLLER_MODE_NORMAL);
    lv_obj_set_width(roller_h,50);
    lv_obj_align(roller_h,LV_ALIGN_CENTER,-60,-20);
    lv_obj_add_event_cb(roller_h,roller_cb,LV_EVENT_VALUE_CHANGED,NULL);

    roller_m=lv_roller_create(scr_cnt);
    lv_obj_add_style(roller_m, &style_sel, LV_PART_SELECTED);
    // 00-59，省略文字同 alarm_ui
    lv_roller_set_options(roller_m,
        "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n"
        "10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n"
        "20\n21\n22\n23\n24\n25\n26\n27\n28\n29\n"
        "30\n31\n32\n33\n34\n35\n36\n37\n38\n39\n"
        "40\n41\n42\n43\n44\n45\n46\n47\n48\n49\n"
        "50\n51\n52\n53\n54\n55\n56\n57\n58\n59",
        LV_ROLLER_MODE_NORMAL);
    lv_obj_set_width(roller_m,50);
    lv_obj_align(roller_m,LV_ALIGN_CENTER,0,-20);
    lv_obj_add_event_cb(roller_m,roller_cb,LV_EVENT_VALUE_CHANGED,NULL);

    roller_s=lv_roller_create(scr_cnt);
    lv_obj_add_style(roller_s, &style_sel, LV_PART_SELECTED);
    lv_roller_set_options(roller_s,lv_roller_get_options(roller_m),LV_ROLLER_MODE_NORMAL);
    lv_obj_set_width(roller_s,50);
    lv_obj_align(roller_s,LV_ALIGN_CENTER,60,-20);
    lv_obj_add_event_cb(roller_s,roller_cb,LV_EVENT_VALUE_CHANGED,NULL);

    update_left();

    /* btn */
    lv_obj_t *btn=lv_btn_create(scr_cnt);
    lv_obj_set_size(btn,80,80);
    lv_obj_set_style_radius(btn,40,0);
    lv_obj_align(btn,LV_ALIGN_CENTER,0,70);
    lv_obj_set_style_bg_color(btn,lv_palette_main(LV_PALETTE_GREEN),0);
    lv_obj_add_event_cb(btn,btn_cb,LV_EVENT_CLICKED,NULL);
    label_btn=lv_label_create(btn);
    lv_label_set_text(label_btn,"开始");
    lv_obj_center(label_btn);

    tick=lv_timer_create(tick_cb,1000,NULL);
    active=true; running=false;
    lv_obj_move_foreground(img);
}
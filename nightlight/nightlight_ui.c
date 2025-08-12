/* nightlight/nightlight_ui.c */
#include "lvgl.h"
#include "nightlight_ui.h"
#include "nightlight/led_ws2812.h"
#include "ui/main_ui.h"
#include "fatfs/fatfs_utils.h"
#include "log.h"
#include <stdbool.h>

#define BTN_W 105
#define BTN_H 60
#define BTN_GAP 10

static lv_obj_t *scr_nl;
static uint8_t   curr_level = 0;
static led_mode_t curr_mode = LED_MODE_WARM;
static bool       led_enabled = true;

/* ——— 返回主界面的回调 ——— */
static void back_cb(lv_event_t *e){
    LV_UNUSED(e);
    img_free((lv_img_dsc_t *)lv_event_get_user_data(e));  /* 释放左上角箭头图片 */
    main_ui_create();           /* 直接重建主 UI */
}

/* ——— 亮度/色温按钮共用回调 ——— */
static void ctrl_cb(lv_event_t *e){
    const char *txt = (const char *)lv_event_get_user_data(e);

    if(strcmp(txt,"up")==0){
        if(curr_level<4) ++curr_level;
    }else if(strcmp(txt,"down")==0){
        if(curr_level>0) --curr_level;
    }else if(strcmp(txt,"warm")==0){
        curr_mode = LED_MODE_WARM;
    }else if(strcmp(txt,"cold")==0){
        curr_mode = LED_MODE_COOL;
    }else if(strcmp(txt,"white")==0){
        curr_mode = LED_MODE_WHITE;
    }
    else if(strcmp(txt,"on")==0){
        led_enabled = true;
    }else if(strcmp(txt,"off")==0){
        led_enabled = false;
        led_ws2812_clear();
        return;
    }
    LOG_I("[nightlight] mode=%d level=%d enabled=%d\r\n",
          curr_mode, curr_level, led_enabled);
    if(led_enabled) led_ws2812_set(curr_mode, curr_level);
}

/* ——— 构建夜灯屏 ——— */
void nightlight_ui_show(void){
    /* 第一次进来要 init LEDs */
    static bool led_init_done=false;
    if(!led_init_done){ led_ws2812_init(); led_init_done=true; }

    /*———— 新建 screen ————*/
    scr_nl = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr_nl, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_nl, LV_OPA_COVER, LV_PART_MAIN);
    lv_scr_load(scr_nl);

    /* 左上角“返回”图片 30×30 */
    lv_img_dsc_t *left_dsc=NULL;
    extern FRESULT img_load(const char*,uint16_t,uint16_t,lv_img_dsc_t**);
    if(img_load("/sd/images/left.bin",30,30,&left_dsc)==FR_OK){
        lv_obj_t *img=lv_img_create(scr_nl);
        lv_img_set_src(img,left_dsc);
        lv_obj_align(img,LV_ALIGN_TOP_LEFT,0,0);
        lv_obj_add_flag(img, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(img, back_cb, LV_EVENT_CLICKED, NULL);
    }

    /* 大按钮布局 2×4 ————*/
    struct { const char *cap; const char *key; uint8_t col; uint8_t row; } info[] = {
        {"暖光","warm", 0,0}, {"冷光","cold", 1,0},
        {"白光","white",0,1}, {"变亮","up",   1,1},
        {"变暗","down", 0,2}, {"开灯","on",     0,3},
        {"关灯","off",   1,3}
    };

    for(size_t i=0;i<sizeof(info)/sizeof(info[0]);++i){
        lv_obj_t *btn=lv_btn_create(scr_nl);
        lv_obj_set_size(btn,BTN_W,BTN_H);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x444444), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn,  LV_OPA_COVER,           LV_PART_MAIN);
        lv_obj_set_style_radius(btn,6,LV_PART_MAIN);
        lv_obj_add_event_cb(btn, ctrl_cb, LV_EVENT_CLICKED, (void *)info[i].key);

        lv_obj_t *lbl=lv_label_create(btn);
        lv_label_set_text(lbl, info[i].cap);
        lv_obj_set_style_text_color(lbl, lv_color_white(), LV_PART_MAIN);
        lv_obj_center(lbl);

        lv_obj_align(btn, LV_ALIGN_TOP_LEFT,
            BTN_GAP + info[i].col*(BTN_W+BTN_GAP),
            30 + BTN_GAP + info[i].row*(BTN_H+BTN_GAP));  /* 30 给左上角箭头让位 */
    }
}

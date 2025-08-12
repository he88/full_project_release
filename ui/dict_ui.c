#include "lvgl.h"
#include "dict_ui.h"
#include "ui/main_ui.h"
#include "fatfs/fatfs_utils.h"
#include "log.h"
#include <string.h>
#include <stdlib.h>

#define TEXT_W     240
#define USER_Y     40
#define BG_COLOR   0xC6F5D6
#define GAP_Y      16

static bool      g_active   = false;
static lv_obj_t *scr        = NULL;
static lv_obj_t *lbl_word   = NULL;
static lv_obj_t *lbl_ans    = NULL;
static lv_img_dsc_t *left_icon = NULL;

bool dict_ui_is_active(void){ return g_active; }

static void _realign(void)
{
    lv_obj_align_to(lbl_ans, lbl_word, LV_ALIGN_OUT_BOTTOM_LEFT, 0, GAP_Y);
}

/* ========== 线程安全回调 ========= */
static void _set_word_cb(void *txt)
{
    lv_label_set_text_fmt(lbl_word, "单词/词组: %s", (char*)txt);
    free(txt); _realign();
}

static void _set_ans_cb(void *txt)
{
    lv_label_set_text_fmt(lbl_ans, "%s", (char*)txt);
    free(txt);
}

static void _reset_cb(void *unused)
{
    LV_UNUSED(unused);
    lv_label_set_text(lbl_word, "单词/词组:");
    lv_label_set_text(lbl_ans , "");
    _realign();
}

void dict_ui_set_word  (const char *w){ if(g_active) lv_async_call(_set_word_cb , strdup(w)); }
void dict_ui_set_answer(const char *a){ if(g_active) lv_async_call(_set_ans_cb  , strdup(a)); }
void dict_ui_reset     (void)          { if(g_active) lv_async_call(_reset_cb   , NULL    ); }

static void back_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    g_active = false;
    main_ui_create();
}

void dict_ui_show(void)
{
    if(g_active) return;

    /* Screen */
    scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_hex(BG_COLOR), LV_PART_MAIN);
    lv_obj_set_style_bg_opa  (scr, LV_OPA_COVER          , LV_PART_MAIN);
    lv_scr_load(scr);

    /* ← 返回 */
    if(!left_icon)
        img_load("/sd/images/left.bin",30,30,&left_icon);
    lv_obj_t *img = lv_img_create(scr);
    lv_img_set_src(img,left_icon);
    lv_obj_align(img,LV_ALIGN_TOP_LEFT,0,0);
    lv_obj_add_flag(img,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(img,back_cb,LV_EVENT_CLICKED,NULL);

    /* WORD: */
    lbl_word = lv_label_create(scr);
    lv_obj_set_width(lbl_word,TEXT_W);
    lv_label_set_long_mode(lbl_word,LV_LABEL_LONG_WRAP);
    lv_obj_clear_flag(lbl_word,LV_OBJ_FLAG_SCROLLABLE);
    lv_label_set_text(lbl_word,"单词/词组:");
    lv_obj_align(lbl_word,LV_ALIGN_TOP_LEFT,0,USER_Y);

    /* answer */
    lbl_ans = lv_label_create(scr);
    lv_obj_set_width(lbl_ans,TEXT_W);
    lv_label_set_long_mode(lbl_ans,LV_LABEL_LONG_WRAP);
    lv_obj_clear_flag(lbl_ans,LV_OBJ_FLAG_SCROLLABLE);
    lv_label_set_text(lbl_ans,"");
    _realign();
    g_active = true;
    LOG_I("[dict_ui] UI ready, mic enabled\r\n");
}

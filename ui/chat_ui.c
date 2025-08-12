/* ui/chat_ui.c —— AI 对话界面（自动换行 + 动态避让） */
#include "lvgl.h"
#include "chat_ui.h"
#include "ui/main_ui.h"
#include "fatfs/fatfs_utils.h"
#include "log.h"
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>

/* ======== 布局常量 ======== */
#define TEXT_W          (240)          /* 固定文本宽度 */
#define USER_Y          (40)           /* “我：” 起始 Y */
#define BG_COLOR        0xADD8E6       /* 淡蓝背景色 */
#define GAP_Y           (16)            /* “黑塔：” 与 “我：” 的垂直间距 */

/* ======== 内部状态 ======== */
static bool      g_chat_active = false;
static lv_obj_t *scr_chat      = NULL;
static lv_obj_t *lbl_user      = NULL;
static lv_obj_t *lbl_bot       = NULL;
static lv_img_dsc_t *left_icon = NULL;   /* 公用箭头 */

/* ——— 对外查询接口 ——— */
bool chat_ui_is_active(void) { return g_chat_active; }

/* ================= LVGL 线程安全更新回调 ================= */
static void _realign_bot(void)
{
    /* 把“黑塔：”挪到“我：”下方 GAP_Y 像素 */
    lv_obj_align_to(lbl_bot, lbl_user, LV_ALIGN_OUT_BOTTOM_LEFT, 0, GAP_Y);
}

static void _set_user_cb(void *txt)
{
    lv_label_set_text_fmt(lbl_user, "我：%s", (char *)txt);
    free(txt);
    _realign_bot();                         /* 关键：实时避让 */
}

static void _set_bot_cb(void *txt)
{
    lv_label_set_text_fmt(lbl_bot, "黑塔：%s", (char *)txt);
    free(txt);
}

static void _reset_cb(void *unused)
{
    LV_UNUSED(unused);
    lv_label_set_text(lbl_user, "我：");
    lv_label_set_text(lbl_bot , "黑塔：");
    _realign_bot();                         /* 复位时也重新排版 */
}

/* ——— 对外接口（任务线程调用） ——— */
void chat_ui_set_user(const char *txt)
{
    if (g_chat_active) lv_async_call(_set_user_cb, strdup(txt));
}
void chat_ui_set_bot(const char *txt)
{
    if (g_chat_active) lv_async_call(_set_bot_cb, strdup(txt));
}
void chat_ui_reset(void)
{
    if (g_chat_active) lv_async_call(_reset_cb, NULL);
}

/* ——— ← 返回键：退出对话界面 ——— */
static void back_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    g_chat_active = false;
    main_ui_create();
}

/* =================== 构建并显示对话界面 =================== */
void chat_ui_show(void)
{
    if (g_chat_active) return;

    /* Screen */
    scr_chat = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr_chat, lv_color_hex(BG_COLOR), LV_PART_MAIN);
    lv_obj_set_style_bg_opa  (scr_chat, LV_OPA_COVER,           LV_PART_MAIN);
    lv_scr_load(scr_chat);

    /* ← 图标 */
    if(!left_icon)
        img_load("/sd/images/left.bin",30,30,&left_icon);
    lv_obj_t *img = lv_img_create(scr_chat);
    lv_img_set_src(img,left_icon);
    lv_obj_align(img,LV_ALIGN_TOP_LEFT,0,0);
    lv_obj_add_flag(img,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(img,back_cb,LV_EVENT_CLICKED,NULL);

    /* “我：” Label */
    lbl_user = lv_label_create(scr_chat);
    lv_obj_set_width(lbl_user, TEXT_W);
    lv_label_set_long_mode(lbl_user, LV_LABEL_LONG_WRAP);
    lv_obj_clear_flag(lbl_user, LV_OBJ_FLAG_SCROLLABLE);
    lv_label_set_text(lbl_user, "我：");
    lv_obj_align(lbl_user, LV_ALIGN_TOP_LEFT, 0, USER_Y);

    /* “黑塔：” Label */
    lbl_bot = lv_label_create(scr_chat);
    lv_obj_set_width(lbl_bot, TEXT_W);
    lv_label_set_long_mode(lbl_bot, LV_LABEL_LONG_WRAP);
    lv_obj_clear_flag(lbl_bot, LV_OBJ_FLAG_SCROLLABLE);
    lv_label_set_text(lbl_bot, "黑塔：");
    _realign_bot();                             /* 初次对齐 */

    g_chat_active = true;
    LOG_I("[chat_ui] UI ready, mic enabled\r\n");
}

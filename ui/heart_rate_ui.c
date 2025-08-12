#include "lvgl.h"
#include "heart_rate_ui.h"

static lv_obj_t *label_hr  = NULL;
static lv_obj_t *label_sos = NULL;
static bool       active   = false;

/* —— 0. 私有：真正修改文字的回调 —— */
static void _set_text_cb(void *hr_p)
{
    uint32_t hr = (uint32_t)(uintptr_t)hr_p;

    /* 1) 更新心率数字 */
    static char buf[16];
    snprintf(buf, sizeof buf, "%u bpm", hr);
    lv_label_set_text(label_hr, buf);

    /* 2) 超过阈值 → 红字 + SOS；否则恢复默认颜色并隐藏 SOS */
    const bool high = (hr > 130);
    if (high) {
        lv_obj_set_style_text_color(label_hr, lv_color_hex(0xFF0000), LV_PART_MAIN);
        lv_obj_clear_flag(label_sos, LV_OBJ_FLAG_HIDDEN);
    } else {
        /* 你的屏幕当前是白底，所以默认用黑字；如果后续改回黑底，这里换成 lv_color_white() 即可 */
        lv_obj_set_style_text_color(label_hr, lv_color_black(), LV_PART_MAIN);
        lv_obj_add_flag(label_sos, LV_OBJ_FLAG_HIDDEN);
    }
}

/* —— 1. 建立全屏 UI —— */
void hr_ui_show(void)
{
    if(active) return;              /* 只建一次 */

    lv_obj_t *scr = lv_obj_create(NULL);
    /* 你当前文件是白底，如果想恢复黑底：把 white→black、文字黑→白 */
    lv_obj_set_style_bg_color(scr, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER,   LV_PART_MAIN);
    lv_scr_load(scr);

    /* 心率数字 */
    label_hr = lv_label_create(scr);
    extern const lv_font_t lv_font_montserrat_32;
    lv_obj_set_style_text_font(label_hr, &lv_font_montserrat_32, LV_PART_MAIN);
    lv_obj_set_style_text_color(label_hr, lv_color_black(),      LV_PART_MAIN);
    lv_label_set_text(label_hr, "-- bpm");
    lv_obj_center(label_hr);  /* 居中 */

    /* SOS 标签（默认隐藏，出现时在数字下方一行） */
    label_sos = lv_label_create(scr);
    lv_obj_set_style_text_font(label_sos, &lv_font_montserrat_32, LV_PART_MAIN);
    lv_obj_set_style_text_color(label_sos, lv_color_hex(0xFF0000), LV_PART_MAIN);
    lv_label_set_text(label_sos, "SOS");
    lv_obj_center(label_sos);
    lv_obj_set_y(label_sos, 40);    /* 往下挪一点，正好在心率下面 */
    lv_obj_add_flag(label_sos, LV_OBJ_FLAG_HIDDEN);

    active = true;
}

/* —— 2. 异步刷新文字 —— */
void hr_ui_update(uint16_t hr)
{
    if(!active) hr_ui_show();       /* 第一次自动建屏 */
    lv_async_call(_set_text_cb, (void *)(uintptr_t)hr);
}

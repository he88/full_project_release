#include "lvgl.h"
#include "alarm_edit_ui.h"
#include "clock/alarm_task.h"
#include "alarm_ui.h"        /* 需要刷新返回界面 */
#include "ui/main_ui.h"
#include "fatfs/fatfs_utils.h"

static lv_img_dsc_t *left_icon=NULL;
static uint8_t g_idx;

static lv_style_t style_sel;
static bool style_init=false;

static void back_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    alarm_ui_reset_active();
    alarm_ui_show();
}

typedef struct { lv_obj_t *rol_h; lv_obj_t *rol_m; } edit_ctx_t;

static void ok_cb(lv_event_t *e)
{
    edit_ctx_t *c = (edit_ctx_t *)lv_event_get_user_data(e);
    lv_obj_t *rol_h = c->rol_h;
    lv_obj_t *rol_m = c->rol_m;

    g_alarms[g_idx].hour    = lv_roller_get_selected(rol_h);
    g_alarms[g_idx].minute  = lv_roller_get_selected(rol_m);
    g_alarms[g_idx].enabled = true;
    g_alarms[g_idx].triggered=false;

    alarm_ui_reset_active();
    alarm_ui_show();          /* 保存后返回 */
}

void alarm_edit_ui_show(uint8_t idx)
{
    g_idx = idx;
    alarm_t *a = &g_alarms[idx];

    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0xCCCCCC), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);
    lv_scr_load(scr);

    if(!left_icon) img_load("/sd/images/left.bin",30,30,&left_icon);
    lv_obj_t *img = lv_img_create(scr); lv_img_set_src(img,left_icon);
    lv_obj_align(img,LV_ALIGN_TOP_LEFT,0,0);
    lv_obj_add_flag(img,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(img,back_cb,LV_EVENT_CLICKED,NULL);

    /* Rollers */
    lv_obj_t *rol_h = lv_roller_create(scr);
    /* ---------- 初始化绿色选中样式一次 ---------- */
    if(!style_init){
        lv_style_init(&style_sel);
        lv_style_set_bg_color (&style_sel, lv_color_hex(0x3CB371));
        lv_style_set_bg_opa   (&style_sel, LV_OPA_COVER);
        lv_style_set_pad_all  (&style_sel, 0);
        lv_style_set_text_color(&style_sel, lv_color_black());
        style_init=true;
    }

    lv_obj_add_style(rol_h,&style_sel,LV_PART_SELECTED);
    lv_roller_set_options(rol_h,
       "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n"
       "13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23",
       LV_ROLLER_MODE_NORMAL);
    lv_roller_set_selected(rol_h,a->hour,LV_ANIM_OFF);
    lv_obj_set_width(rol_h,60);
    lv_obj_align(rol_h,LV_ALIGN_CENTER,-40,0);

    lv_obj_t *rol_m = lv_roller_create(scr);
    lv_roller_set_options(rol_m,
       "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n"
       "10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n"
       "20\n21\n22\n23\n24\n25\n26\n27\n28\n29\n"
       "30\n31\n32\n33\n34\n35\n36\n37\n38\n39\n"
       "40\n41\n42\n43\n44\n45\n46\n47\n48\n49\n"
       "50\n51\n52\n53\n54\n55\n56\n57\n58\n59",
       LV_ROLLER_MODE_NORMAL);
    lv_roller_set_selected(rol_m,a->minute,LV_ANIM_OFF);
    lv_obj_set_width(rol_m,60);
    lv_obj_add_style(rol_m,&style_sel,LV_PART_SELECTED);
    lv_obj_align(rol_m,LV_ALIGN_CENTER,40,0);

    /* OK btn */
    lv_obj_t *btn = lv_btn_create(scr);
    lv_obj_set_size(btn,80,40);
    lv_obj_align(btn,LV_ALIGN_BOTTOM_MID,0,-30);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl,"确定");
    lv_obj_center(lbl);
    static edit_ctx_t ctx;
    ctx.rol_h = rol_h;
    ctx.rol_m = rol_m;
    lv_obj_add_event_cb(btn, ok_cb, LV_EVENT_CLICKED, &ctx);
}

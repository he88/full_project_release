#pragma once
#include <stdint.h>

void hr_ui_show(void);           /* 第一次拿到心率时调用，建屏幕 */
void hr_ui_update(uint16_t hr);  /* 每包数据都调，用来刷新数字 */

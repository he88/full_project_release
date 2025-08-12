#ifndef __DICT_UI_H__
#define __DICT_UI_H__
#include <stdbool.h>
void dict_ui_show(void);
bool dict_ui_is_active(void);
void dict_ui_set_word(const char *word);            /* 显示用户发音 */
void dict_ui_set_answer(const char *answer);        /* 显示 DeepSeek 回应 */
void dict_ui_reset(void);
#endif
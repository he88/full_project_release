#ifndef CHAT_UI_H
#define CHAT_UI_H

#include <stdbool.h>

/* 进入 AI 对话界面 */
void chat_ui_show(void);
bool chat_ui_is_active(void);

void chat_ui_set_user(const char *txt);
void chat_ui_set_bot (const char *txt);
void chat_ui_reset   (void);


#endif /* CHAT_UI_H */

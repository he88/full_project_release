#ifndef __MESSAGE_TASK_H__
#define __MESSAGE_TASK_H__

#include <stdint.h>

typedef enum { MSG_CHAT = 0, MSG_DICT } msg_mode_t;

#define MESSAGE_TASK_STACK_SIZE     1024
#define MESSAGE_TASK_PRIORITY       10

#define MESSAGE_TASK_QUEUE_LENGTH  5      // 队列可存放多少条待发送文本

void message_task_queue_init(void);        /* 只负责建队列 */
void message_task(void *pvParameters);     /* 任务入口 */


int message_task_send_ex(const char *text, msg_mode_t mode);
/* 兼容旧代码 */
static inline int message_task_send(const char *txt){
    return message_task_send_ex(txt, MSG_CHAT);
}
static inline int message_task_send_dict(const char *txt){
    return message_task_send_ex(txt, MSG_DICT);
}

#endif /* __MESSAGE_TASK_H__ */

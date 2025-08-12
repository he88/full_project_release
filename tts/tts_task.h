#ifndef __TTS_TASK_H__
#define __TTS_TASK_H__

#define TTS_TASK_STACK_SIZE     2048
#define TTS_TASK_PRIORITY       11          /* 比 message_task 稍低就行 */

void tts_task(void *pvParameters);
int  tts_task_send(const char *text);       /* 对外调用接口 */

#endif /* __TTS_TASK_H__ */

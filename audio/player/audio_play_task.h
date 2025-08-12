#ifndef AUDIO_PLAY_TASK_H
#define AUDIO_PLAY_TASK_H

#include <stdint.h>

/* 4 KB 堆栈，够跑 FATFS、DMA */
#define AUDIO_PLAY_STACK_SIZE     (1024)
#define AUDIO_PLAY_TASK_PRIORITY  (configMAX_PRIORITIES - 2)

void audio_play_task(void *pvParameters);

#endif /* AUDIO_PLAY_TASK_H */

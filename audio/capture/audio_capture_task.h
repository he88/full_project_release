#ifndef AUDIO_CAPTURE_TASK_H
#define AUDIO_CAPTURE_TASK_H

#define AUDIO_CAP_STACK_SIZE      (3072)
#define AUDIO_CAP_TASK_PRIORITY   (configMAX_PRIORITIES - 7)
#define RX_CHUNK_BYTES  32000U
#define RX_CHUNK_CNT    (TOTAL_BYTES / RX_CHUNK_BYTES)          /* 20 */

void audio_capture_task(void *pvParameters);

#endif

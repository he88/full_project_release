#include "audio_utils.h"
#include "audio/audio_init/audio_init.h"
#include "fatfs/fatfs_utils.h"
#include "bflb_mtimer.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>
#include <stdio.h>

static void wav_task(void *pv)
{
    const char *path = pv;
    int16_t *pcm = NULL; UINT len = 0;
    if (wav_load(path, &pcm, &len) != FR_OK) goto quit;

    audio_hw_init();
    audio_dma_start((uint32_t)pcm, len);
    while (audio_is_playing()) vTaskDelay(pdMS_TO_TICKS(20));
    wav_free(pcm);

quit:  
    free((void *)path);
    vTaskDelete(NULL);
}

int audio_play_wav_async(const char *path)
{
    TaskHandle_t h = NULL;
    if (xTaskCreate(wav_task, "WAV", 1024, (void *)strdup(path),
                    configMAX_PRIORITIES - 3, &h) != pdPASS) {
        return -1;
    }
    return 0;
}
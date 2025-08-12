#include "audio_play_task.h"
#include "audio/audio_init/audio_init.h"       // 新增：包含硬件初始化接口
#include "audio/capture/audio_capture_task.h"
#include "fatfs/fatfs_utils.h"           // wav_load、wav_free
#include "bflb_mtimer.h"
#include <string.h>
#include <stdio.h>

/**
 * @brief  音频播放任务：加载 WAV、启动 DMA、监测播放结束、释放内存
 * @param  pvParameters  忽略
 */
void audio_play_task(void *pvParameters)
{
    (void)pvParameters;
    printf("\r\n[AUDIO_PLAY] 开始准备播放。\r\n");

    // ---------- 1. 读取 WAV ----------
    int16_t *pcm_buf = NULL;
    UINT      pcm_len = 0;
    FRESULT fr = wav_load("/sd/audio/hi_16k.wav", &pcm_buf, &pcm_len);
    if (fr != FR_OK) {
        printf("[AUDIO_PLAY] WAV 读取失败（FRESULT=%d），文件可能不存在？\r\n", fr);
        vTaskDelete(NULL);
        return;
    }
    printf("[AUDIO_PLAY] WAV 加载成功，大小 %u 字节。\r\n", pcm_len);

    // ---------- 2. 硬件层面初始化 ----------
    audio_hw_init();

    // ---------- 3. 启动 DMA 音频播放 ----------
    audio_dma_start((uint32_t)pcm_buf, pcm_len);

    // ---------- 4. 等待播放结束 ----------
    while (audio_is_playing()) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    // ---------- 5. 释放 PCM 缓存 ----------
    wav_free(pcm_buf);
    printf("[AUDIO_PLAY] 播放结束，内存已释放。\r\n");

    // 如果后面要做别的，比如语音对话，就不要 vTaskDelete 也行，
    xTaskCreate(audio_capture_task, "AUDIO_CAP", AUDIO_CAP_STACK_SIZE,
            NULL, AUDIO_CAP_TASK_PRIORITY, NULL);
    // 但目前保持原样，任务结束后自杀。
    vTaskDelete(NULL);
}

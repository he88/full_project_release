/* -------------------------------------------------------------
 *  audio_capture_task.c  —  “长按录音、松手/超时停止” 版本
 * ------------------------------------------------------------*/
#include "audio_capture_task.h"
#include "audio/audio_init/audio_init.h"

#include "bflb_gpio.h"
#include "bflb_mtimer.h"
#include "ff.h"                     /* FatFs */
#include "fatfs/fatfs_utils.h"

#include "board.h"                  /* SD 卡 & Codec GPIO */
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>
#include <stdio.h>

#include "ui/chat_ui.h"
#include "ui/dict_ui.h"
#include "stt/baidu_stt_stream.h"
#include "llm_client/message_task.h"

/* ==== 本任务用到的固定参数（与 audio_init 保持一致） ==== */
#define SAMPLE_RATE         16000U                      /* Hz */
#define BYTES_PER_FRAME     4U                          /* 16-bit * 2ch */
#define MAX_REC_SEC         10U                         /* 最长录 10 s */
#define MAX_REC_BYTES       (SAMPLE_RATE * 2U * MAX_REC_SEC)

#define RX_CHUNK_BYTES      32000U                      /* 每帧 DMA 大小 */
#define TX_CHUNK_BYTES  16000U

/* ———— 录音任务 ———— */
void audio_capture_task(void *pvParameters)
{
    (void)pvParameters;

    /* ---------- GPIO33：按键输入 ---------- */
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");
    bflb_gpio_init(gpio, GPIO_PIN_33,
                   GPIO_INPUT | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_0);

    printf("[AUDIO_CAP] 按住 GPIO33 开始录音（最长 10 s），松手或超时自动停止。\r\n");

    uint8_t *rx_chunk = pvPortMalloc(TX_CHUNK_BYTES);

    if (!rx_chunk) {
        printf("[AUDIO_CAP] pvPortMalloc(rx_chunk) 失败，任务退出。\r\n");
        goto cleanup;
    }
    
    // 打印rx_chunk 的地址
    printf("[AUDIO_CAP] rx_chunk 地址: %p\r\n", rx_chunk);

    for (;;) {

        /* 同时支持 chat_ui / dict_ui，二者都不活跃才睡觉 */
         if (!chat_ui_is_active() && !dict_ui_is_active()) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        /* ---------- 等待按键被按下（低电平） ---------- */
        while (bflb_gpio_read(gpio, GPIO_PIN_33) != 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }

        if (dict_ui_is_active())
            dict_ui_reset();
        else
            chat_ui_reset();

        /* 打开流式 STT 连接 */
        int dev_pid = dict_ui_is_active() ? 1737 : 1537;
        if (baidu_stt_stream_open(8000, dev_pid) != 0) {
            printf("[AUDIO_CAP] stream_open 失败\r\n");
            continue;    /* 放弃本轮 */
        }

        printf("[AUDIO_CAP] >>> 开始录音 <<<\r\n");
        TickType_t start_tick = xTaskGetTickCount();
        uint32_t   sent_bytes = 0;

        /* ---------- 主录音循环 ---------- */
        while (1) {

            /* ① 超时？ */
            if ((xTaskGetTickCount() - start_tick) >= pdMS_TO_TICKS(MAX_REC_SEC * 1000)) {
                printf("[AUDIO_CAP] 已达到 10 s 上限，停止录音。\r\n");
                break;
            }
            /* ② 松手？ */
            if (bflb_gpio_read(gpio, GPIO_PIN_33) != 0) {
                printf("[AUDIO_CAP] 按键松开，停止录音。\r\n");
                break;
            }
            // /* ③ 缓冲区满？（正常情况下不会） */
            // if (offset >= MAX_REC_BYTES) {
            //     printf("[AUDIO_CAP] rec_buf 已满，停止录音。\r\n");
            //     break;
            // }

            /* 单次收 TX_CHUNK_BYTES 即 0.5 s */
            uint32_t this_chunk = TX_CHUNK_BYTES;

            /* —— 启动一次 DMA 收音 —— */
            audio_rx_start((uint32_t)rx_chunk, this_chunk);

            /* 等待 DMA 完成 */
            while (!audio_rx_done()) {
                vTaskDelay(pdMS_TO_TICKS(2));
            }

            /* ---- 抽 L 声道并就地降采样到 8 kHz ---- */
            uint32_t frames = this_chunk / BYTES_PER_FRAME;    /* 4B/帧 */
            int16_t *src = (int16_t *)rx_chunk;                /* L,R,L,R,... */
            /* 在同一缓冲就地写回： */
            for (uint32_t f = 0; f < frames / 2; f++) {
                src[f] = src[f*4];          /* 丢右声道 + 丢一帧 */
            }
            int down_bytes = frames / 2 * 2;    /* 8kHz 单声道字节数 */

            /* —— 立即作为 chunk 发送 —— */
            if (baidu_stt_stream_send(src, down_bytes) != 0) {
                printf("[AUDIO_CAP] send_chunk 失败\r\n");
                break;
            }
            sent_bytes += down_bytes;
        }


        /* ---------- 结束流式上传并取文字 ---------- */
        char stt_txt[256] = {0};
        if (baidu_stt_stream_close(stt_txt, sizeof stt_txt) == 0) {
            if (dict_ui_is_active()) {
                dict_ui_set_word(stt_txt);
                message_task_send_dict(stt_txt);   /* 词典模式 */
            } else {
                chat_ui_set_user(stt_txt);
                message_task_send(stt_txt);        /* 普通对话 */
            }
            printf("[AUDIO_CAP] 语音识别结果：%s  (总发送 %u B)\r\n",
                    stt_txt, sent_bytes);
            // /* --- 把识别文字投喂给 DeepSeek --- */
            // if (strlen(stt_txt) > 0) {
            //     if (message_task_send(stt_txt) != 0) {
            //         printf("[AUDIO_CAP] 🚨 message_task_send 失败（队列满？）\r\n");
            //     } else {
            //         printf("[AUDIO_CAP] ✔ 已发送给大模型\r\n");
            //     }
            // }
        } else {
            printf("[AUDIO_CAP] 语音识别失败\r\n");
        }

        // /* ---------- 保存到 /sd/audio/testpcm.txt ---------- */
        // if (offset > 0) {       
        //     FATFS fs;
        //     FIL   fp;
        //     FRESULT fr;

        //     board_sdh_gpio_init();
        //     fatfs_sdh_driver_register();

        //     fr = f_mount(&fs, "/sd", 1);
        //     if (fr == FR_OK) {

        //         /* 若目录不存在，创建 /sd/audio */
        //         f_mkdir("/sd/audio");

        //         fr = f_open(&fp, "/sd/audio/testpcm.txt",
        //                     FA_CREATE_ALWAYS | FA_WRITE);
        //         if (fr == FR_OK) {

        //             const int16_t *p = (const int16_t *)rec_buf;
        //             uint32_t samples = offset / 2;      /* 2 B/样本 */
        //             char line[12];                      /* "-32768\n" */
        //             UINT bw;

        //             for (uint32_t i = 0; i < samples; i++) {
        //                 int n = snprintf(line, sizeof(line), "%d\n", p[i]);
        //                 f_write(&fp, line, n, &bw);
        //             }

        //             f_close(&fp);
        //             printf("[AUDIO_CAP] 已保存 %u 字节 PCM -> /sd/audio/testpcm.txt\r\n", offset);
        //         } else {
        //             printf("[AUDIO_CAP] f_open 失败 (err=%d)\r\n", fr);
        //         }
        //         f_mount(NULL, "/sd", 1);    /* 卸载 */
        //     } else {
        //         printf("[AUDIO_CAP] f_mount 失败 (err=%d)，无法写 SD 卡。\r\n", fr);
        //     }
        // } else {
        //     printf("[AUDIO_CAP] 录音长度为 0，未写文件。\r\n");
        // }

        // /* ---------- 资源清理 ---------- */
        // vPortFree(rec_buf);

        /* 按键仍保持低电平？做个简单防抖，等它完全抬高再进入下一轮 */
        while (bflb_gpio_read(gpio, GPIO_PIN_33) == 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    cleanup:                          /* —— 统一出口 —— */
        if (rx_chunk) {               /* 万一 malloc 成功了又挂了，别忘了擦屁股 */
            vPortFree(rx_chunk);
        }
        vTaskDelete(NULL);            /* 最后再把任务送走 */
}

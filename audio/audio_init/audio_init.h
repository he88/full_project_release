#ifndef AUDIO_INIT_H
#define AUDIO_INIT_H

#include <stdint.h>
#include <stdbool.h>

#define SAMPLE_RATE        16000U
#define CHANNEL_NUM        2U
#define SAMPLE_WIDTH       16U
#define BYTES_PER_FRAME (2 /*bytes/sample*/ * 2 /*channels*/)
#define FADE_MS      5

/**
 * @brief  音频硬件整体初始化
 *         包括 I2S GPIO、MCLK 输出、DMA、ES8388 Codec 等。
 *         后续如果需要变更 I2S 参数，就在这里改，不要到处翻代码。
 */
void audio_hw_init(void);

/**
 * @brief  启动 DMA 传输，将 PCM 数据推送给 I2S 播放
 * @param  pcm_addr    PCM 数据缓冲区首地址（地址对齐、已放到 PSRAM 或堆里）
 * @param  pcm_bytes   PCM 数据长度（单位字节），必须是 2 字节对齐
 *
 * @note   这部分代码原来在 audio_play_task 里“厚颜无耻”的塞了一堆，
 *         现在统统搬到这里来。如果 DMA LLIs 不够，也是这里打印“欲哭无泪”的提示。
 */
void audio_dma_start(uint32_t pcm_addr, uint32_t pcm_bytes);

/**
 * @brief  检查 DMA 是否正在忙（播放是否结束）
 * @retval true  正在播放
 * @retval false 已经播放完毕
 */
bool audio_is_playing(void);

void audio_rx_start(uint32_t buf_addr, uint32_t buf_bytes);  /* 新增：RX */
bool audio_rx_done(void);                                    /* 标志位 */

#endif /* AUDIO_INIT_H */

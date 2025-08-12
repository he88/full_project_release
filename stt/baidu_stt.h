#ifndef __BAIDU_STT_H__
#define __BAIDU_STT_H__

#include <stdint.h>

/**
 * @brief  初始化（若已拿到 token 会自动复用）
 * @retval 0 成功；其余值失败
 */
int baidu_stt_init(void);

/**
 * @brief  把一段 PCM 数据送到百度短语音识别 REST-API
 *
 * @param  pcm          PCM 数据缓冲区（16 kHz / 16-bit / 单声道）
 * @param  pcm_len      字节数
 * @param  out_text     输出缓冲，用于保存识别结果（UTF-8，末尾自动补 '\0'）
 * @param  out_text_sz  输出缓冲区大小
 *
 * @retval 0  成功，out_text 内为识别文字
 * @retval -1 仍未初始化（baidu_stt_init() 失败）
 * @retval -2 HTTPS/HTTP 请求失败
 * @retval -3 JSON 解析失败
 */
int baidu_stt_pcm_to_text(const uint8_t *pcm, int pcm_len,
                          char *out_text, int out_text_sz);

#endif /* __BAIDU_STT_H__ */

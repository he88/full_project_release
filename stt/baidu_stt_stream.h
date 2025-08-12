#ifndef _BAIDU_STT_STREAM_H_
#define _BAIDU_STT_STREAM_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 打开 TCP/TLS 连接并发送带 chunked 的 HTTP 头 */
int  baidu_stt_stream_open(int sample_rate /*8000 or 16000*/, int dev_pid);

/* 发送一段语音数据（自动加 chunk-size 行和 CRLF）*/
int  baidu_stt_stream_send(const void *data, int len);

/* 写终止块，读取 JSON，返回 0=成功；text_out 放识别文字 */
int  baidu_stt_stream_close(char *text_out, int text_sz);

#ifdef __cplusplus
}
#endif
#endif

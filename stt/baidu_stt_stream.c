#include "baidu_stt_stream.h"
#include "FreeRTOS.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

static int s_fd = -1;
static char s_token[128] =
    "换成你的token喵";

#define STT_HOST  "vop.baidu.com"
#define STT_PORT  80          /* 明文就够快，如需 TLS 改 443 + SSL 封装 */

int baidu_stt_stream_open(int sample_rate, int dev_pid)
{
    struct hostent *he = gethostbyname(STT_HOST);
    if (!he) return -1;

    s_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (s_fd < 0) return -1;

    struct sockaddr_in sa = {
        .sin_family = AF_INET,
        .sin_port   = htons(STT_PORT)
    };
    memcpy(&sa.sin_addr, he->h_addr, he->h_length);
    if (connect(s_fd, (struct sockaddr*)&sa, sizeof sa) != 0) {
        close(s_fd); s_fd = -1; return -1;
    }

    /* —— 发送 HTTP 头（Transfer-Encoding: chunked）—— */
    char header[256];
    int n = snprintf(header, sizeof header,
        "POST /server_api?"
        "cuid=bl616-demo&dev_pid=%d&token=%s HTTP/1.1\r\n"
        "Host: "STT_HOST"\r\n"
        "Transfer-Encoding: chunked\r\n"
        "Content-Type: audio/pcm;rate=%d\r\n"
        "Connection: keep-alive\r\n\r\n",
        dev_pid,
        s_token, sample_rate);

    return (write(s_fd, header, n) == n) ? 0 : -1;
}

static int _write_chunk(const void *data, int len)
{
    char hex[10];
    int  hlen = sprintf(hex, "%x\r\n", len);
    if (write(s_fd, hex, hlen) != hlen) return -1;
    if (write(s_fd, data, len)         != len)  return -1;
    if (write(s_fd, "\r\n", 2)         != 2)    return -1;
    return 0;
}

int baidu_stt_stream_send(const void *data, int len)
{
    return (s_fd >= 0) ? _write_chunk(data, len) : -1;
}

int baidu_stt_stream_close(char *text_out, int text_sz)
{
    if (s_fd < 0) return -1;
    /* 终止块 */
    if (write(s_fd, "0\r\n\r\n", 5) != 5) {
        close(s_fd); s_fd = -1; return -1;
    }
    /* 读完整响应（4 KB 足够） */
    char buf[4096];
    int  n = read(s_fd, buf, sizeof buf - 1);
    close(s_fd); s_fd = -1;
    if (n <= 0) return -1;
    buf[n] = '\0';

    printf("[STT] RAW <<<\\r\\n%.*s\\r\\n", n, buf);   // ★新增：整包打印

    /* 找 JSON 体 */
    char *body = strstr(buf, "\r\n\r\n");
    if (!body) return -1;
    body += 4;

    /* -------- 去掉前面的 "chunk-size\\r\\n" -------- */
    char *json = strstr(body, "\r\n");   /* 找第 1 个 CRLF */
    if (!json) return -1;
    json += 2;                           /* 指向真正的 '{' */
    char *end = strstr(json, "\r\n");    /* 截掉结尾的 CRLF */
    if (end) *end = '\0';

    cJSON *root = cJSON_Parse(json);
    if (!root) return -1;

    int ret = -1;
    cJSON *err = cJSON_GetObjectItem(root, "err_no");
    if (cJSON_IsNumber(err) && err->valueint == 0) {
        cJSON *arr = cJSON_GetObjectItem(root, "result");
        if (cJSON_IsArray(arr) && cJSON_GetArraySize(arr) > 0) {
            const char *txt = cJSON_GetArrayItem(arr,0)->valuestring;
            strncpy(text_out, txt, text_sz-1);
            text_out[text_sz-1] = '\0';
            ret = 0;
        }
    }
    cJSON_Delete(root);
    return ret;
}

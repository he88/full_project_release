/*
 * stt/baidu_stt.c —— 用百度短语音识别 API 把 PCM ↦ 文字
 *
 * 依赖：
 *   · https.h / bl_https.*  —— 已在工程里，用 https_request() 发送 HTTPS
 *   · cJSON                 —— Bouffalo-SDK 已默认编进来
 */

#include "FreeRTOS.h"
#include "stt/baidu_stt.h"

#include "https.h"
#include "bl_error.h"

#include "cJSON.h"
#include "log.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>


#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include <errno.h>
#include <fcntl.h>

/*============= 你的百度云账号凭据 =============*/
#define BAIDU_API_KEY   "换成你的API KEY喵"
#define BAIDU_SECRET_KEY "换成你的SECRET KEY喵"
/*============================================*/

#define TOKEN_HOST      "aip.baidubce.com"
#define TOKEN_PATH_FMT  "/oauth/2.0/token?grant_type=client_credentials&client_id=%s&client_secret=%s"

#define STT_HOST        "vop.baidu.com"
#define STT_PATH        "/server_api"
#define STT_PORT        80
#define CHUNK   2048

static inline uint32_t ms_now(void)
{
    return (uint32_t)(xTaskGetTickCount() * 1000UL / configTICK_RATE_HZ);
}
#define TS(tag)  do { \
        printf("[TS] %-12s %9u ms\r\n", tag, ms_now() - t0); \
    } while (0)

/*——— 内部全局变量 ———*/
static char      g_token[128]   = {0};
static uint32_t  g_token_ts_ms  = 0;     /* FreeRTOS tick → ms */
static const uint32_t TOKEN_LIFETIME_MS = 26 * 24 * 3600 * 1000UL; /* 26 天保险 */

static int http_request(const char *host, uint16_t port,
                        const uint8_t *req, int req_len,
                        uint8_t *rsp, int *rsp_len)
{
    /* ------- DNS -------- */
    struct hostent *he = gethostbyname(host);
    if (!he) {
        printf("[STT] DNS 解析失败: %s\r\n", host);
        return -1;
    }

    /* ------- socket / connect -------- */
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        printf("[STT] socket() 失败\r\n");
        return -1;
    }

    struct sockaddr_in sa = {
        .sin_family = AF_INET,
        .sin_port   = htons(port)
    };
    memcpy(&sa.sin_addr, he->h_addr, he->h_length);

    if (connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) {
        printf("[STT] connect() 失败, errno=%d\r\n", errno);
        close(fd);
        return -1;
    }

    /* ------- 关掉 NONBLOCK，改为阻塞 ------- */
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags & O_NONBLOCK) {
        fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
    }

    /* 发送/接收超时：防锁死 */
    struct timeval tv = { .tv_sec = 8, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    int sent = 0;
    while (sent < req_len) {
        /* 等待套接字可写（避免立即堵住） */
        fd_set wset;
        FD_ZERO(&wset);
        FD_SET(fd, &wset);
        if (select(fd + 1, NULL, &wset, NULL, &tv) <= 0) {
            printf("[STT] send 等待超时/错误, errno=%d\r\n", errno);
            close(fd);
            return -1;
        }

        int this_len = req_len - sent;
        if (this_len > CHUNK) this_len = CHUNK;

        int n = send(fd, req + sent, this_len, 0);
        if (n > 0) {
            sent += n;
        } else if (errno == EINTR) {
            continue;                   /* 被中断：重来 */
        } else {
            printf("[STT] send 失败, errno=%d\r\n", errno);
            close(fd);
            return -1;
        }
    }
    printf("[STT] 已全部发送 %d 字节\r\n", sent);

    /* ------- 读取响应 ------- */
    int off = 0;
    while (off < *rsp_len) {
        int n = recv(fd, rsp + off, *rsp_len - off, 0);
        if (n > 0) {
            off += n;
        } else if (n == 0) {          /* 对端关闭 */
            break;
        } else if (errno == EINTR) {
            continue;
        } else {
            /* 超时或其它错误 */
            break;
        }
    }
    close(fd);
    *rsp_len = off;

    /* ------- 取 HTTP 状态码 ------- */
    int code = -2; /* 默认失败 */
    if (off >= 12 && !memcmp(rsp, "HTTP/1.", 7)) {
        code = (rsp[9]-'0')*100 + (rsp[10]-'0')*10 + (rsp[11]-'0');
    }
    return code;    /* 200 = OK */
}

static uint32_t tick_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * 1000UL / configTICK_RATE_HZ);
}

/*——— 极简 Base64 编码（一次性把全部数据编码到新缓冲）———*/
static const char b64_tbl[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static char *base64_encode(const uint8_t *in, int len, int *out_len)
{
    int olen = ((len + 2) / 3) * 4;
    char *out = pvPortMalloc(olen + 1);
    if (!out) return NULL;

    char *p = out;
    for (int i = 0; i < len; i += 3) {
        uint32_t v = in[i] << 16;
        if (i + 1 < len) v |= in[i + 1] << 8;
        if (i + 2 < len) v |= in[i + 2];

        *p++ = b64_tbl[(v >> 18) & 0x3F];
        *p++ = b64_tbl[(v >> 12) & 0x3F];
        *p++ = (i + 1 < len) ? b64_tbl[(v >> 6) & 0x3F] : '=';
        *p++ = (i + 2 < len) ? b64_tbl[v & 0x3F] : '=';
    }
    *p = '\0';
    if (out_len) *out_len = olen;
    return out;
}


/*========= 外部可见函数 =========*/

int baidu_stt_init(void)
{
    /* ★ 临时硬编码 token（有效期 2025-07-18 左右）★ */
    strcpy(g_token,
        "24.7a07fd43232028d81e55fac154e58739.2592000.1757495504.282335-119219296");
    g_token_ts_ms = tick_ms();          /* 标记“已获取” */
    return 0;                           /* 不再访问 aip.baidubce.com */
}

static int build_json_payload(const uint8_t *pcm, int pcm_len,
                              char **out_json, int *out_json_len)
{
    /* 1) PCM → Base64 */
    int b64_len = 0;
    char *b64 = base64_encode(pcm, pcm_len, &b64_len);
    if (!b64) return -1;

    /* 2) 拼 JSON */
    const char *json_fmt =
        "{"
        "\"format\":\"pcm\","
        "\"rate\":8000,"
        "\"channel\":1,"
        "\"cuid\":\"bl616-demo\","
        "\"token\":\"%s\","
        "\"len\":%d,"
        "\"speech\":\"%s\","
        "\"dev_pid\":1536"
        "}";

    int jlen = snprintf(NULL, 0, json_fmt, g_token, pcm_len, b64);
    char *json = pvPortMalloc(jlen + 1);
    if (!json) {
        vPortFree(b64);
        return -1;
    }
    sprintf(json, json_fmt, g_token, pcm_len, b64);
    *out_json = json;
    *out_json_len = jlen;

    vPortFree(b64);
    return 0;
}

int baidu_stt_pcm_to_text(const uint8_t *pcm, int pcm_len,
                          char *out_text, int out_text_sz)
{
    uint32_t t0 = ms_now();

    /* ---------- 1. 保证 token 可用 ---------- */
    TS("start");
    if (baidu_stt_init() != 0) {
        printf("[STT] Token 初始化失败\n");
        return -1;
    }
    TS("token");

    /* ---------- 2. 生成 HTTP 请求 ---------- */
    char header[256];
    int  header_len = snprintf(header, sizeof header,
        "POST " STT_PATH
        "?token=%s&cuid=bl616-demo&dev_pid=1536 HTTP/1.1\r\n"
        "Host: " STT_HOST "\r\n"
        "Content-Type: audio/pcm;rate=8000\r\n"
        "Content-Length: %d\r\n"
        "Connection: keep-alive\r\n"
        "\r\n",
        g_token, pcm_len);

    int req_len = header_len + pcm_len;
    uint8_t *req = pvPortMalloc(req_len);
    if (!req) {
        printf("[STT] 请求内存分配失败\n");
        return -2;
    }
    memcpy(req, header, header_len);
    memcpy(req + header_len, pcm, pcm_len);
    TS("build_req");

    /* ---------- 3. 发送 HTTP 请求并接收响应 ---------- */
    uint8_t *rsp = pvPortMalloc(4096);
    if (!rsp) {
        vPortFree(req);
        printf("[STT] 响应内存分配失败\n");
        return -2;
    }
    int rsp_len = 4096;

    int status = http_request(STT_HOST, STT_PORT,
                              req, req_len,
                              rsp, &rsp_len);

    vPortFree(req);

    TS("http_req");

    if (status != 200) {
        printf("[STT] HTTP 状态码错误: %d\n", status);
        vPortFree(rsp);
        return -2;
    }
    rsp[rsp_len] = '\0';

    /* ---------- 4. 取出 JSON 体 ---------- */
    char *body = strstr((char *)rsp, "\r\n\r\n");
    if (!body) {
        printf("[STT] 未找到 HTTP 响应体\n");
        vPortFree(rsp);
        return -3;
    }
    body += 4;
    TS("get_body");

    /* ---------- 5. 解析 JSON ---------- */
    cJSON *root = cJSON_Parse(body);
    vPortFree(rsp);
    if (!root) {
        printf("[STT] JSON 解析失败\n");
        return -3;
    }

    cJSON *err = cJSON_GetObjectItem(root, "err_no");
    if (!cJSON_IsNumber(err) || err->valueint != 0) {
        printf("[STT] 识别错误, err_no=%d\n", cJSON_IsNumber(err) ? err->valueint : -1);
        cJSON_Delete(root);
        return -3;
    }

    cJSON *res_arr = cJSON_GetObjectItem(root, "result");
    if (!cJSON_IsArray(res_arr) || cJSON_GetArraySize(res_arr) == 0) {
        printf("[STT] 未找到识别结果\n");
        cJSON_Delete(root);
        return -3;
    }
    cJSON *txt = cJSON_GetArrayItem(res_arr, 0);
    if (!cJSON_IsString(txt)) {
        printf("[STT] 结果不是字符串\n");
        cJSON_Delete(root);
        return -3;
    }
    TS("json_parse");

    /* ---------- 6. 输出识别文本 ---------- */
    strncpy(out_text, txt->valuestring, out_text_sz - 1);
    out_text[out_text_sz - 1] = '\0';

    cJSON_Delete(root);
    TS("done");
    return 0;
}

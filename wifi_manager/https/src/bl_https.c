#include <stdio.h>
#include <FreeRTOS.h>
#include <task.h>
// #include <aos/kernel.h>
#include <stdlib.h>
#include <string.h>
// #include <cli.h>
// #include <utils_log.h>

#include "https.h"
#include "bl_error.h"
#include "bl_https.h"
#include "mbedtls/ssl.h"

#include "bflb_mtimer.h"
#include "llm_client/message_task.h"

#define DBG_TAG "HTTP/S"
#include "log.h"

#define IS_ERR_CODE(x)   ((x) <= 0 && (x) >= -999)
#define IS_PTR(x)        (!IS_ERR_CODE(x))

void *memmem(const void *haystack, size_t n, const void *needle, size_t m);

void *memmem(const void *haystack, size_t n, const void *needle, size_t m)
{
	const unsigned char *y = (const unsigned char *)haystack;
	const unsigned char *x = (const unsigned char *)needle;

	size_t j, k, l;

	if (m > n || !m || !n)
		return NULL;

	if (1 != m) {
		if (x[0] == x[1]) {
			k = 2;
			l = 1;
		} else {
			k = 1;
			l = 2;
		}

		j = 0;
		while (j <= n - m) {
			if (x[1] != y[j + 1]) {
				j += k;
			} else {
				if (!memcmp(x + 2, y + j + 2, m - 2)
				    && x[0] == y[j])
					return (void *)&y[j];
				j += l;
			}
		}
	} else
		do {
			if (*y == *x)
				return (void *)y;
			y++;
		} while (--n);

	return NULL;
}

static int isdigit_c(int c)
{
    return c >= '0' && c <= '9';
}

static int proc_http_head(const uint8_t *buf, int buf_len, int *status_code, int *body_start_off, int *clen)
{
    char status_code_buf[4] = { '\0', '\0', '\0', '\0' };
    void *head_end_pos = NULL;

    if (buf_len < 16) { // "HTTP/1.1 XYZ\r\n\r\n"
        return BL_HTTPSC_RET_HTTP_ERR;
    }
    if (!((memcmp(buf, "HTTP/1.0 ", 9) == 0) || (0 == memcmp(buf, "HTTP/1.1 ", 9)))) {
        return BL_HTTPSC_RET_HTTP_ERR;
    }

    memcpy(status_code_buf, buf + 9, 3);
    if (!(isdigit_c(status_code_buf[0]) && isdigit_c(status_code_buf[1]) && isdigit_c(status_code_buf[2]))) {
        return BL_HTTPSC_RET_HTTP_ERR;
    }
    *status_code = atoi(status_code_buf);

    if ((head_end_pos = memmem(buf, buf_len, "\r\n\r\n", 4)) == NULL) {
        return BL_HTTPSC_HEAD_END_NOT_FOUND;
    }
    *body_start_off = (uint8_t *)head_end_pos - buf + 4;

    /* 找 content-length: NNN */
    const char *p = strcasestr((const char *)buf,"content-length:");
    *clen = p ? atoi(p+15) : -1;          /* 15 = strlen("content-length:") */

    return BL_HTTPSC_OK;
}

/* parm server(in):       hostname or ip address of https server
 * parm port(in):         https server port
 * parm request(in):      https request
 * parm req_len(in):      https request len(excluding '\0')
 * parm response(out):    https response(excluding http header)
 * parm res_len(in, out): pass in buffer capacity, pass out real body length
 * return:                HTTP status code  或  BL_HTTPSC_* 错误码
 */
int https_request(const char *server, uint16_t port,
                  const uint8_t *request, int req_len,
                  uint8_t *response, int *res_len)
{
    /* ———— 原始变量保持不动 ———— */
    uint8_t *rcv_buf = NULL;
    int      buf_sz  = 16 * 1024;        /* 单次 TLS 读缓冲 */
    int32_t  fd, ret, send_ret, rcv_ret;
    int      resp_write_off = 0;
    int      http_head_done = 0;
    int      status_code    = BL_HTTPSC_RET_ERR;
    int      ret_val        = BL_HTTPSC_OK;

    /* 【新增】Content-Length，-1 表示未知（靠对端关闭） */
    int      content_len    = -1;

    /* ———— 申请一次性读缓冲 ———— */
    rcv_buf = malloc(buf_sz);
    if (!rcv_buf) {
        return BL_HTTPSC_RET_ERR_MEM;
    }
    memset(rcv_buf, 0, buf_sz);

    /* —— 建立 TLS 连接 —— */
    fd = blTcpSslConnect(server, port);
    if (IS_ERR_CODE(fd)) {
        free(rcv_buf);
        return BL_HTTPSC_RET_ERR;
    }

    /* 等握手完成（沿用原逻辑，略） */
    int cnt = 0;
    while ((ret = blTcpSslState(fd)) != BL_TCP_NO_ERROR) {
        vTaskDelay(pdMS_TO_TICKS(100));
        cnt += 100;
        if (ret == BL_TCP_CONNECT_ERR || cnt > BL_HTTPS_RET_TIMEOUT) {
            ret_val = (ret == BL_TCP_CONNECT_ERR) ?
                       BL_HTTPSC_RET_ERR : BL_HTTPSC_RET_TIMEOUT;
            goto exit;
        }
    }

    /* —— 发送 HTTP 请求 —— */
    send_ret = blTcpSslSend(fd, request, req_len);
    if (send_ret <= 0) {
        ret_val = BL_HTTPSC_RET_ERR;
        goto exit;
    }

    /* ============================================================
     *  主循环：不断 mbedtls_ssl_read，直到
     *    1) 已知 Content-Length 且收满，或
     *    2) 对端关闭（read 返回 0），或
     *    3) 发生错误
     * ========================================================== */
    while (1) {
        rcv_ret = blTcpSslRead(fd, rcv_buf, buf_sz);

        if (rcv_ret > 0) {                         /* 读到数据 */
            if (!http_head_done) {
                int body_off = -1;
                /* 解析 HTTP 头，带出 body 起始偏移 & status_code */
                int ph_ret = proc_http_head(rcv_buf, rcv_ret,
                                            &status_code,
                                            &body_off,
                                            &content_len);     /* 【修改】新版可传回 content_len；若你没改函数签名，可自行在这里解析 Content-Length */

                if (ph_ret != BL_HTTPSC_OK) {
                    /* 头部还没完全收到，再读 */
                    continue;
                }
                /* 将 body 部分写入输出缓冲 */
                int write_len = rcv_ret - body_off;
                int copy = write_len;
                if (resp_write_off + copy > *res_len)
                    copy = *res_len - resp_write_off;   /* 只拷得下的部分 */

                memcpy(response + resp_write_off,
                    rcv_buf  + body_off, copy);
                resp_write_off += copy;
                http_head_done = 1;
            } else {
                /* 纯 body 数据 */
                if (resp_write_off + rcv_ret > *res_len) {
                    ret_val = BL_HTTPSC_RET_ERR_BUF_TOO_SMALL;
                    goto exit;
                }
                int copy = rcv_ret;
                if (resp_write_off + copy > *res_len)          /* 超框时只拷剩余空间 */
                copy = *res_len - resp_write_off;
                memcpy(response + resp_write_off, rcv_buf, copy);
                resp_write_off += copy;
            }

            /* 【新增】判断是否已收满 Content-Length */
            if (content_len > 0 && resp_write_off >= content_len) {
                break;      /* 全部收完 */
            }
            /* 否则继续 read… */
        }
        else if (rcv_ret == 0) {
            /* WANT_READ 或对端关闭：先让出 CPU，再继续等；
               若 head 已完成且 content_len<0，收到 0 视为结束 */
            if (http_head_done && content_len < 0) {
                break;      /* 分块编码 / 服务器主动关闭，认为结束 */
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        else {  /* rcv_ret < 0 —— 读错误 */
            ret_val = BL_HTTPSC_RET_ERR;
            goto exit;
        }
    }

exit:
    /* 关闭 TLS 连接并清理 */
    if (IS_PTR(fd)) {
        blTcpSslDisconnect(fd);
    }
    free(rcv_buf);

    /* 把真正写入的 body 长度回传 */
    *res_len = resp_write_off;

    /* 正常返回 status_code，否则返回 error code */
    return (ret_val == BL_HTTPSC_OK) ? status_code : ret_val;
}


void test_0(void)
{
    const char *host = "10.89.110.120";
    const uint8_t send_buf[] = "GET /1M HTTP/1.1\r\n"
                               //"Host: httpbin.org\r\n"
                               "User-Agent: curl/7.58.0\r\n"
                               //"accept: application/json\r\n\r\n";
                               "\r\n";
    uint8_t *buf;
    int resp_len;
    int status_code;

    buf = malloc(16 * 1024);
    if (NULL == buf) {
        LOG_E("malloc\r\n");
        return;
    }

    resp_len = 16 * 1024;
    status_code = https_request(host, 443, send_buf, sizeof(send_buf) - 1, buf, &resp_len);

    LOG_I("test_0: status_code %d, resp_len %d\r\n", status_code, resp_len);

    free(buf);
}

// static void test_1(void)
// {
//     const char *host = "www.baidu.com";
//     const uint8_t send_buf[] = "GET / HTTP/1.1\r\n"
//                                "Host: www.baidu.com\r\n"
//                                "User-Agent: curl/7.58.0\r\n"
//                                "accept: application/json\r\n"
//                                "\r\n";
//     uint8_t *buf;
//     int resp_len;
//     int status_code;

//     buf = malloc(16 * 1024);
//     if (NULL == buf) {
//         LOG_E("malloc\r\n");
//         return;
//     }

//     resp_len = 16 * 1024;

//     uint32_t start_time = 0, stop_time = 0;
//     start_time = xTaskGetTickCount();
//     status_code = https_request(host, 443, send_buf, sizeof(send_buf) - 1, buf, &resp_len);
//     stop_time = xTaskGetTickCount();

//     LOG_I("total time:%d ms\r\n", (stop_time - start_time));
//     LOG_I("test_1: status_code %d, resp_len %d\r\n", status_code, resp_len);
//     buf[resp_len] = '\0';
//     LOG_I("resp body: %s\r\n", buf);

//     free(buf);
// }
static void test_1(void)
{
    const char *host = "api.siliconflow.cn";

    const char *json_body =
        "{"
        "\"model\": \"deepseek-ai/DeepSeek-V3\","
        "\"messages\": [{"
            "\"role\": \"user\","
            "\"content\": \"如何看待北京邮电大学?\""
        "}],"
        "\"stream\": false,"
        "\"max_tokens\": 512,"
        "\"stop\": null,"
        "\"temperature\": 0.7,"
        "\"top_p\": 0.7,"
        "\"top_k\": 50,"
        "\"frequency_penalty\": 0.5,"
        "\"n\": 1,"
        "\"response_format\": { \"type\": \"text\" },"
        "\"tools\": [{"
            "\"type\": \"function\","
            "\"function\": {"
                "\"description\": \"<string>\","
                "\"name\": \"<string>\","
                "\"parameters\": {},"
                "\"strict\": false"
            "}"
        "}]"
        "}";

    char *send_buf = malloc(2048);  // 多预留点空间
    if (!send_buf) {
        LOG_E("malloc send_buf fail\r\n");
        return;
    }

    sprintf((char *)send_buf,
        "POST /v1/chat/completions HTTP/1.1\r\n"
        "Host: api.siliconflow.cn\r\n"
        "Authorization: Bearer 换成自己的Bearer\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n"
        "\r\n"
        "%s",
        strlen(json_body),
        json_body);

    uint8_t *buf = malloc(16 * 1024);
    if (NULL == buf) {
        LOG_E("malloc resp buf fail\r\n");
        free(send_buf);
        return;
    }

    int resp_len = 16 * 1024;
    uint32_t start_time = xTaskGetTickCount();
    int status_code = https_request(host, 443, (uint8_t *)send_buf, strlen(send_buf), buf, &resp_len);
    uint32_t stop_time = xTaskGetTickCount();

    LOG_I("total time: %d ms\r\n", (stop_time - start_time));
    LOG_I("test_1: status_code %d, resp_len %d\r\n", status_code, resp_len);
    buf[resp_len] = '\0';
    LOG_I("resp body: %s\r\n", buf);

    free(buf);
    free(send_buf);
}


#if 0
static void test_2(void)
{
    const char *host = "10.89.110.120";
    const uint8_t send_buf[] = "GET /403 HTTP/1.1\r\n"
                               "\r\n";
    uint8_t *buf;
    int resp_len;
    int status_code;

    buf = malloc(16 * 1024);
    if (NULL == buf) {
        LOG_E("malloc\r\n");
        return;
    }

    resp_len = 16 * 1024;
    status_code = https_request(host, 443, send_buf, sizeof(send_buf) - 1, buf, &resp_len);

    LOG_I("test_2: status_code %d, resp_len %d\r\n", status_code, resp_len);

    free(buf);
}

static void test_3(void)
{
    const char *host = "10.89.110.120";
    const uint8_t send_buf[] = "GET / HTTP/1.1\r\n"
                               "\r\n";
    uint8_t *buf;
    int resp_len;
    int status_code;

    buf = malloc(16 * 1024);
    if (NULL == buf) {
        LOG_E("malloc\r\n");
        return;
    }

    resp_len = 16 * 1024;
    status_code = https_request(host, 443, send_buf, sizeof(send_buf) - 1, buf, &resp_len);

    LOG_I("test_3: status_code %d, resp_len %d\r\n", status_code, resp_len);

    free(buf);
}
#endif


static void test_https_entry(void *arg)
{
    //test_0();
    test_1();
    //test_2();
    //test_3();

    vTaskDelete(NULL);
}

#ifdef CONFIG_SHELL
#include <shell.h>

extern uint32_t wifi_state;
static int check_wifi_state(void)
{
    if (wifi_state == 1)
    {
        return 0;
    } else {
        return 1;
    }
}

int cmd_https_test(int argc, char **argv)
{
    uint32_t ret = 0;

    ret = check_wifi_state();
    if (ret != 0) {
        printf("your wifi not connected!\r\n");
        return 0;
    }

    xTaskCreate(test_https_entry,(char*)"test_https", 8192, NULL, 10, NULL);

    return 0;
}

static int cmd_message_test(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: message_test <your_text>\r\n");
        return 0;
    }

    /* 将用户输入的文本拼成一个字符串，然后送给 message_task_send */
    /* 这里简单处理一下，假设用户所有参数合并在一起就是要发送的文本 */
    char buffer[256];
    memset(buffer, 0, sizeof(buffer));

    // 把 argv[1..] 拼在一起
    int i;
    for (i = 1; i < argc; i++) {
        strcat(buffer, argv[i]);
        if (i < (argc - 1)) {
            strcat(buffer, " ");
        }
    }

    message_task_send(buffer);
    return 0;
}

SHELL_CMD_EXPORT_ALIAS(cmd_message_test, message_test, send your text to deepseek);

SHELL_CMD_EXPORT_ALIAS(cmd_https_test, wifi_https_test, wifi https client test);
#endif

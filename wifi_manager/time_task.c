/* time_task.c ----------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include <stdint.h>
#include "log.h"
#include "bflb_rtc.h"
#include <time.h>

/* ---------- 顶部宏区 ---------- */
#define NTP_SERVER       "ntp.tencent.com"
#define NTP_PORT         123
#define NTP_PKT_LEN      48
#define NTP_EPOCH_DIFF   2208988800UL   /* 1900→1970 */
#define NTP_TIMEOUT_MS   3000
#define NTP_MAX_RETRY    5              /* ← 新增：最大重试次数 */
#define TZ_OFFSET_SEC    (8 * 3600)     /* ← 新增：北京时间 */

/* 把 NTP 秒数转成 YYYY-MM-DD HH:MM:SS ------------------------------*/
static void epoch_to_utc(uint32_t t,
                         int *yy, int *MM, int *dd,
                         int *hh, int *mm, int *ss)
{
    /* 1. 拆出时分秒 --------------------------------------------------*/
    *ss =  t          % 60; t /= 60;
    *mm =  t          % 60; t /= 60;
    *hh =  t          % 24; t /= 24;

    /* 2. 计算日期 ----------------------------------------------------*/
    static const int dim[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    int y = 1970;
    while (1) {
        int leap = ( (y%4==0 && y%100) || (y%400==0) );
        int diy  = leap ? 366 : 365;
        if (t < diy) break;
        t -= diy; y++;
    }
    int m;
    for (m = 0; m < 12; m++) {
        int d = dim[m] + (m==1 && ((y%4==0 && y%100) || (y%400==0)));
        if (t < d) break;
        t -= d;
    }
    *yy = y;
    *MM = m + 1;
    *dd = t + 1;
}

static void ntp_time_task(void *arg)
{
    for (int attempt = 1; attempt <= NTP_MAX_RETRY; ++attempt) {

        int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock < 0) {
            LOG_E("NTP socket() 失败, attempt %d/%d\r\n", attempt, NTP_MAX_RETRY);
            goto retry;
        }

        struct timeval tv = {
            .tv_sec  = NTP_TIMEOUT_MS / 1000,
            .tv_usec = (NTP_TIMEOUT_MS % 1000) * 1000
        };
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        struct hostent *he = gethostbyname(NTP_SERVER);
        if (!he) {
            LOG_E("DNS 解析 %s 失败, attempt %d/%d\r\n",
                  NTP_SERVER, attempt, NTP_MAX_RETRY);
            close(sock); goto retry;
        }

        struct sockaddr_in sa = {
            .sin_family = AF_INET,
            .sin_port   = htons(NTP_PORT),
        };
        memcpy(&sa.sin_addr, he->h_addr, he->h_length);

        uint8_t pkt[NTP_PKT_LEN] = {0};
        pkt[0] = 0x1B;  /* LI=0, VN=3, Mode=3 */

        if (sendto(sock, pkt, sizeof(pkt), 0,
                   (struct sockaddr *)&sa, sizeof sa) < 0) {
            LOG_E("NTP sendto() 失败, attempt %d/%d\r\n",
                  attempt, NTP_MAX_RETRY);
            close(sock); goto retry;
        }

        socklen_t len = sizeof sa;
        if (recvfrom(sock, pkt, sizeof(pkt), 0,
                     (struct sockaddr *)&sa, &len) < 0) {
            LOG_E("NTP recv 超时/失败, attempt %d/%d\r\n",
                  attempt, NTP_MAX_RETRY);
            close(sock); goto retry;
        }
        close(sock);

        /* -------- 解析成功 -------- */
        uint32_t secs_be;
        memcpy(&secs_be, pkt + 40, 4);
        /* 先升到 64 位再做减法/加法，绝不让它溢回 32 位            */
        uint64_t unix64 = (uint64_t)ntohl(secs_be) - NTP_EPOCH_DIFF + TZ_OFFSET_SEC;
        uint32_t unix_sec = (uint32_t)unix64;

        int Y, M, D, h, m, s;
        epoch_to_utc(unix_sec, &Y, &M, &D, &h, &m, &s);

        struct bflb_tm tm = {
            .tm_sec  = s,
            .tm_min  = m,
            .tm_hour = h,
            .tm_mday = D,
            .tm_mon  = M - 1,       /* struct tm 0-11 */
            .tm_year = Y - 1900,    /* 1900-based   */
        };
        bflb_rtc_set_utc_time(&tm);

        LOG_I("┃ 北京时间 %04d-%02d-%02d %02d:%02d:%02d ┃\r\n",
              Y, M, D, h, m, s);

        vTaskDelete(NULL);          /* 成功后结束任务 */
        return;

    retry:
        vTaskDelay(pdMS_TO_TICKS(500));   /* 轻微喘口气再来 */
    }

    LOG_E("NTP 同步连续失败 %d 次，放弃。\r\n", NTP_MAX_RETRY);
    vTaskDelete(NULL);
}

void ntp_time_task_start(void)
{
    /* 防止被重复拉起 */
    static TaskHandle_t handle = NULL;
    if (handle == NULL) {
        xTaskCreate(ntp_time_task, "NTP", 320, NULL, 12, &handle);
    }
}

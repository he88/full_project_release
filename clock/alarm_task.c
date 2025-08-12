#include "alarm_task.h"
#include "bflb_rtc.h"
#include "audio/audio_utils.h"
#include "FreeRTOS.h"
#include "task.h"
#include "log.h"
#include "ui/main_ui.h"          /* ← 统一取当前秒数 */

/* ---------- 3 组默认闹钟 ---------- */
alarm_t g_alarms[3] = {
    {7,  0, ALARM_ONCE   , true , false},
    {7,  0, ALARM_WEEKDAY, false, false},
    {9,  0, ALARM_WEEKEND, false, false},
};

/* ---------- 工具 ---------- */
static inline bool is_weekday(uint8_t w){ return w>=1 && w<=5; } /* 0=Sun */
static inline bool is_weekend(uint8_t w){ return w==0 || w==6;  }

static bool match_day(const alarm_t *a, uint8_t wday)
{
    switch(a->type){
        case ALARM_ONCE:    return true;
        case ALARM_WEEKDAY: return is_weekday(wday);
        case ALARM_WEEKEND: return is_weekend(wday);
    }
    return false;
}

/* 距离下一次闹钟还有多少秒；负值=无闹钟 */
int32_t alarm_next_delta_sec(void)
{
    struct bflb_tm rtc_now;               /* 只需 wday */
    bflb_rtc_get_utc_time(&rtc_now);

    uint32_t now_sec_day = main_ui_get_now_sec() % 86400;  /* 当天 0-86400 秒 */

    int32_t best = -1;
    for(int i=0;i<3;i++){
        alarm_t *a=&g_alarms[i];
        if(!a->enabled)                 continue;
        if(a->type==ALARM_ONCE && a->triggered) continue;

        /* 从今天开始往后找 7 天内的第一次符合 */
        for(int d=0; d<7; d++){
            uint8_t w = (rtc_now.tm_wday + d) % 7;
            if(!match_day(a, w)) continue;

            uint32_t tgt  = a->hour*3600 + a->minute*60;
            int32_t  delta= (int32_t)tgt - (int32_t)now_sec_day + 86400*d;
            if(delta<=0) continue;          /* 今天已过 */
            if(best<0 || delta<best) best=delta;
            break;
        }
    }
    return best;
}

/* ---------- 任务：每秒检查一次 ---------- */
void alarm_task(void *pv)
{
    (void)pv;
    while(1){
        struct bflb_tm rtc_now;  bflb_rtc_get_utc_time(&rtc_now);
        uint32_t sec_of_day = main_ui_get_now_sec() % 86400;   /* 0-86399 */
        uint8_t  tm_sec     = sec_of_day % 60;                 /* 秒字段 */

        for(int i=0;i<3;i++){
            alarm_t *a=&g_alarms[i];
            if(!a->enabled)                         continue;
            if(a->type==ALARM_ONCE && a->triggered) continue;
            if(!match_day(a, rtc_now.tm_wday))      continue;

            /* 到点且在该分钟的第 0 秒触发一次 */
            if(a->hour*3600 + a->minute*60 == sec_of_day && tm_sec==0){
                LOG_I("[alarm] RING - %02u:%02u (type=%d)\r\n",
                      a->hour,a->minute,a->type);
                audio_play_wav_async("/sd/audio/wakeup.wav");

                if(a->type==ALARM_ONCE){
                    a->triggered = true;
                    a->enabled   = false;           /* 响过就关闭 */
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

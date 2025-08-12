#pragma once
#include <stdint.h>
#include <stdbool.h>

#define ALARM_TASK_STACK     512
#define ALARM_TASK_PRIORITY  3

typedef enum {
    ALARM_ONCE = 0,      /* 只响一次 */
    ALARM_WEEKDAY,       /* 仅工作日 */
    ALARM_WEEKEND        /* 仅周末   */
} alarm_type_t;

typedef struct {
    uint8_t      hour;        /* 0-23  */
    uint8_t      minute;      /* 0-59  */
    alarm_type_t type;        /* 上面 3 种之一 */
    bool         enabled;     /* false=关闭/灰, true=打开/绿 */
    bool         triggered;   /* ALARM_ONCE 专用：响过就置 1 */
} alarm_t;

/* 全局 3 组闹钟实例（UI / 任务公用） */
extern alarm_t g_alarms[3];

/* 计算距离下一次闹钟的秒数；若 <0 表示当前没有闹钟 */
int32_t alarm_next_delta_sec(void);

/* FreeRTOS 任务入口 */
void alarm_task(void *pvParameters);

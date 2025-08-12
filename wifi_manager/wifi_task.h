#ifndef __WIFI_TASK_H__
#define __WIFI_TASK_H__

#include <stdint.h>

#define WIFI_STACK_SIZE    (1536)
#define WIFI_TASK_PRIORITY (16)

void wifi_manager_task(void *pvParameters);

extern volatile uint32_t wifi_state;

#endif /* __WIFI_TASK_H__ */

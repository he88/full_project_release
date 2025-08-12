#ifndef __LVGL_TASK_H__
#define __LVGL_TASK_H__

#include <stdint.h>

#define LVGL_STACK_SIZE    (2048)
#define LVGL_TASK_PRIORITY (6)

void lvgl_task(void *pvParameters);


#endif /* __LVGL_TASK_H__ */

/* nightlight/led_ws2812.h */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LED_MODE_WARM,  /* 黄色 */
    LED_MODE_COOL,  /* 蓝色  */
    LED_MODE_WHITE, /* 白色  */
} led_mode_t;

/* 亮度等级 0~4 → 点亮 11/16/21/26/33 颗 */
void led_ws2812_init(void);
void led_ws2812_set(led_mode_t mode, uint8_t level); /* level ∈ [0,4] */
void led_ws2812_clear(void);

#ifdef __cplusplus
}
#endif

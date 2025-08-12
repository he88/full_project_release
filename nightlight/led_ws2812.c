/* nightlight/led_ws2812.c */
#include "led_ws2812.h"
#include "bflb_gpio.h"
#include "bflb_mtimer.h"
#include "board.h"

#define LED_NUM 33
#define WS_PIN  GPIO_PIN_34
#define CPU_FREQ_MHZ 144U
#define NS_PER_CYCLE (1000 / CPU_FREQ_MHZ * 7)
#define CYC_T0H ((350  + NS_PER_CYCLE/2)/NS_PER_CYCLE)
#define CYC_T1H ((700  + NS_PER_CYCLE/2)/NS_PER_CYCLE)
#define CYC_TPER ((1250 + NS_PER_CYCLE/2)/NS_PER_CYCLE)

static struct bflb_device_s *gpio;

static inline void delay_cyc(uint32_t c){while(c--)__asm__ volatile("nop");}
static inline void ws_bit(uint8_t b){
    bflb_gpio_set(gpio, WS_PIN);
    delay_cyc(b?CYC_T1H:CYC_T0H);
    bflb_gpio_reset(gpio, WS_PIN);
    delay_cyc((b?CYC_TPER-CYC_T1H:CYC_TPER-CYC_T0H));
}
static void ws_byte(uint8_t v){for(int8_t i=7;i>=0;--i)ws_bit((v>>i)&1);}
static inline void ws_color(uint8_t g,uint8_t r,uint8_t b){ws_byte(g);ws_byte(r);ws_byte(b);}
static inline void ws_latch(void){bflb_gpio_reset(gpio,WS_PIN);bflb_mtimer_delay_us(80);}
static inline uint8_t gamma2(uint8_t x){return (uint16_t)x*(uint16_t)x/255;}

static const uint8_t COLOR_TABLE[3][3]={ /* G,R,B 顺序 */
    {255,255,  0}, /* warm  黄 */
    {  0,  0,255}, /* cool  蓝 */
    {255,255,255}  /* white 白 */
};

void led_ws2812_init(void){
    gpio = bflb_device_get_by_name("gpio");
    bflb_gpio_init(gpio, WS_PIN,
        GPIO_OUTPUT | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
    led_ws2812_set(LED_MODE_WHITE, 0); /* 上电默认全灭 */
}

void led_ws2812_set(led_mode_t mode, uint8_t level){
    if(mode>LED_MODE_WHITE) return;
    if(level>4) level=4;

    uint8_t red   = COLOR_TABLE[mode][1];
    uint8_t green = COLOR_TABLE[mode][0];
    uint8_t blue  = COLOR_TABLE[mode][2];

    uint8_t lit = 11 + level*5;        /* 11,16,21,26,33 */

    for(uint8_t i=0;i<LED_NUM;++i){
        if(i<lit) ws_color(gamma2(green),gamma2(red),gamma2(blue));
        else      ws_color(0,0,0);
    }
    ws_latch();
}

void led_ws2812_clear(void)
{
    for (uint8_t i = 0; i < LED_NUM; ++i) ws_color(0,0,0);
    ws_latch();
}


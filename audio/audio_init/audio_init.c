#include "audio_init.h"
#include "board.h"
#include "bflb_gpio.h"
#include "bl616_glb.h"
#include "bflb_dma.h"
#include "bflb_i2s.h"
#include "bsp_es8388.h"
#include "bflb_mtimer.h"
#include "bflb_l1c.h"

/* --------- ES8388 参数，同 Demo --------- */
static ES8388_Cfg_Type g_es8388_cfg = {
    .work_mode      = ES8388_CODEC_MDOE,
    .role           = ES8388_SLAVE,
    .mic_input_mode = ES8388_SINGLE_ENDED_MIC,
    .mic_pga        = ES8388_MIC_PGA_24DB,
    .i2s_frame      = ES8388_LEFT_JUSTIFY_FRAME,
    .data_width     = ES8388_DATA_LEN_16,
};

/* --------- 全局外设句柄 --------- */
static struct bflb_device_s *i2s0 = NULL;
static struct bflb_device_s *dma_tx = NULL;
static struct bflb_device_s *dma_rx = NULL;

static volatile uint8_t g_rx_done = 0;
static void dma_rx_isr(void *arg)
{
    (void)arg;
    g_rx_done = 1;                   /* 只是丢个旗子，主循环再处理 */
}

/* 空洞的中断回调，只为 debug 时看个输出 */
static void dma_tx_isr(void *arg)
{
    (void)arg;
    // printf("[AUDIO_INIT] DMA 传输完成，播放结束。\r\n");
}

/* --------- GPIO、MCLK 输出 初始化 --------- */
static void audio_i2s_gpio_init(void)
{
    struct bflb_device_s *gpio = bflb_device_get_by_name("gpio");

    bflb_gpio_init(gpio, GPIO_PIN_1,  GPIO_FUNC_I2S | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);   /* FS  */
    bflb_gpio_init(gpio, GPIO_PIN_10, GPIO_FUNC_I2S | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);   /* DI  */
    bflb_gpio_init(gpio, GPIO_PIN_3,  GPIO_FUNC_I2S | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);   /* DO  */
    bflb_gpio_init(gpio, GPIO_PIN_0,  GPIO_FUNC_I2S | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);   /* BCLK*/
    bflb_gpio_init(gpio, GPIO_PIN_2,  GPIO_FUNC_CLKOUT | GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);/* MCLK*/
}

static void audio_mclk_out_init(void)
{
    /* 25 MHz 时钟给 ES8388，当年官方就是这么干的 */
    GLB_Set_I2S_CLK(ENABLE, 2, GLB_I2S_DI_SEL_I2S_DI_INPUT, GLB_I2S_DO_SEL_I2S_DO_OUTPT);
    GLB_Set_Chip_Clock_Out2_Sel(GLB_CHIP_CLK_OUT_2_I2S_REF_CLK);
}

/* --------- Codec 初始化（必须在 I2S 外设初始化前执行） --------- */
static void audio_codec_init(void)
{
    board_i2c0_gpio_init();     /* Codec 走 I²C 配置 */
    ES8388_Init(&g_es8388_cfg);
    ES8388_Set_Voice_Volume(70);
}

/* --------- I2S + DMA 初始化（在 Codec 初始化后执行） --------- */
static void audio_i2s_init(void)
{
    /* -------- I2S 主机，16 kHz / 16bit / 双通道 -------- */
    struct bflb_i2s_config_s i2s_cfg = {
        .bclk_freq_hz     = 16000 * 16 * 2,
        .role             = I2S_ROLE_MASTER,
        .format_mode      = I2S_MODE_LEFT_JUSTIFIED,
        .channel_mode     = I2S_CHANNEL_MODE_NUM_2,
        .frame_width      = I2S_SLOT_WIDTH_16,
        .data_width       = I2S_SLOT_WIDTH_16,
        .fs_offset_cycle  = 0,
        .tx_fifo_threshold= 4,
        .rx_fifo_threshold= 0,
    };

    i2s0 = bflb_device_get_by_name("i2s0");
    bflb_i2s_init(i2s0, &i2s_cfg);
    bflb_i2s_link_txdma(i2s0, true);      /* 只播不录，RX 爱谁谁 */
    bflb_i2s_link_rxdma(i2s0, true);
}

static void audio_dma_init(void)
{
    struct bflb_dma_channel_config_s tx_cfg = {
        .direction        = DMA_MEMORY_TO_PERIPH,
        .src_req          = DMA_REQUEST_NONE,
        .dst_req          = DMA_REQUEST_I2S_TX,
        .src_addr_inc     = DMA_ADDR_INCREMENT_ENABLE,
        .dst_addr_inc     = DMA_ADDR_INCREMENT_DISABLE,
        .src_burst_count  = DMA_BURST_INCR1,
        .dst_burst_count  = DMA_BURST_INCR1,
        .src_width        = DMA_DATA_WIDTH_16BIT,
        .dst_width        = DMA_DATA_WIDTH_16BIT,
    };

    dma_tx = bflb_device_get_by_name("dma0_ch0");
    bflb_dma_channel_init(dma_tx, &tx_cfg);
    bflb_dma_channel_irq_attach(dma_tx, dma_tx_isr, NULL);
}

static void audio_dma_rx_init(void)
{
    /* 完整照抄你给的 demo 配置参数 */
    struct bflb_dma_channel_config_s rx_cfg = {
        .direction        = DMA_PERIPH_TO_MEMORY,
        .src_req          = DMA_REQUEST_I2S_RX,
        .dst_req          = DMA_REQUEST_NONE,
        .src_addr_inc     = DMA_ADDR_INCREMENT_DISABLE,
        .dst_addr_inc     = DMA_ADDR_INCREMENT_ENABLE,
        .src_burst_count  = DMA_BURST_INCR1,
        .dst_burst_count  = DMA_BURST_INCR1,
        .src_width        = DMA_DATA_WIDTH_16BIT,
        .dst_width        = DMA_DATA_WIDTH_16BIT,
    };
    dma_rx = bflb_device_get_by_name("dma0_ch1");
    bflb_dma_channel_init(dma_rx, &rx_cfg);
    bflb_dma_channel_irq_attach(dma_rx, dma_rx_isr, NULL);
}

/**
 * @brief  公开接口：硬件整体初始化（与原版顺序一模一样）
 */
void audio_hw_init(void)
{
    // 1) I2S GPIO + MCLK 输出
    audio_i2s_gpio_init();
    audio_mclk_out_init();

    // 2) Codec 初始化（必须在 I2S 外设初始化前）
    audio_codec_init();

    // 3) I2S 外设 & DMA 通道 初始化
    audio_i2s_init();
    audio_dma_init();
    audio_dma_rx_init();
}

/**
 * @brief  公开接口：启动一次 DMA 传输（与原版逻辑完全一致）
 * @param  pcm_addr    PCM 数据缓冲区首地址
 * @param  pcm_bytes   PCM 数据长度（单位字节），必须 2 字节对齐
 */
void audio_dma_start(uint32_t pcm_addr, uint32_t pcm_bytes)
{
    enum { SLICE_BYTES = 4 * 1024, MAX_LLI = 128 };
    static int16_t  silence_buf[SLICE_BYTES / 2];
    static struct bflb_dma_channel_lli_pool_s lli_pool[MAX_LLI];
    static struct bflb_dma_channel_lli_transfer_s transfers[MAX_LLI];

    // —— 先准备 “静音” 节点 —— 
    memset(silence_buf, 0, SLICE_BYTES);
    bflb_l1c_dcache_clean_range(silence_buf, SLICE_BYTES);

    uint32_t node = 0;
    const uint32_t silence_nodes = 5;   // 至少需要 5 段静音
    for (uint32_t i = 0; i < silence_nodes && node < MAX_LLI; i++) {
        transfers[node].src_addr = (uint32_t)silence_buf;
        transfers[node].dst_addr = (uint32_t)DMA_ADDR_I2S_TDR;
        transfers[node].nbytes   = SLICE_BYTES;
        node++;
    }

    // —— 再分块把实际 PCM 数据装到后面 —— 
    uint32_t bytes_left = pcm_bytes;
    while (bytes_left && node < MAX_LLI) {
        uint32_t this_len = (bytes_left > SLICE_BYTES) ? SLICE_BYTES : bytes_left;
        transfers[node].src_addr = pcm_addr + (pcm_bytes - bytes_left);
        transfers[node].dst_addr = (uint32_t)DMA_ADDR_I2S_TDR;
        transfers[node].nbytes   = this_len;
        bflb_l1c_dcache_clean_range((void*)(pcm_addr + (pcm_bytes - bytes_left)), this_len);
        bytes_left -= this_len;
        node++;
    }
    if (bytes_left) {
        printf("[AUDIO_INIT] PCM 太长，LLI 不够。\r\n");
        return;
    }

    // —— 原版对第一段 PCM 做淡入 —— 
    uint32_t first_pcm_idx = silence_nodes;
    uint8_t *pcm0 = (uint8_t*)transfers[first_pcm_idx].src_addr;
    uint32_t seg_bytes = transfers[first_pcm_idx].nbytes;
    uint32_t total_frames = seg_bytes / BYTES_PER_FRAME;
    uint32_t ramp_frames  = 16000 * FADE_MS / 1000;
    if (ramp_frames > total_frames) ramp_frames = total_frames;

    for (uint32_t f = 0; f < ramp_frames; f++) {
        float gain = (float)f / (ramp_frames - 1);
        int16_t *frame = (int16_t*)(pcm0 + f * BYTES_PER_FRAME);
        frame[0] = (int16_t)(frame[0] * gain);
        frame[1] = (int16_t)(frame[1] * gain);
    }
    bflb_l1c_dcache_clean_range(pcm0, ramp_frames * BYTES_PER_FRAME);

    // —— 装载 LLI && 启动 DMA —— 
    uint32_t lli_num = bflb_dma_channel_lli_reload(dma_tx, lli_pool, MAX_LLI, transfers, node);
    bflb_dma_channel_start(dma_tx);

    // —— 与原版一致：打开 I2S TX，让数据推送到 ES8388 —— 
    bflb_i2s_feature_control(i2s0, I2S_CMD_DATA_ENABLE, I2S_CMD_DATA_ENABLE_TX);
}

/**
 * @brief  公开接口：检查 DMA 是否仍在传输
 * @retval true  播放中
 * @retval false 播放结束
 */
bool audio_is_playing(void)
{
    return bflb_dma_channel_isbusy(dma_tx);
}

/* ---------- 对外：启动一次 RX，配一段 LLI 然后开 DMA ---------- */
void audio_rx_start(uint32_t buf_addr, uint32_t buf_bytes)
{
    static struct bflb_dma_channel_lli_pool_s rx_pool[4];
    static struct bflb_dma_channel_lli_transfer_s rx_xfer[1];

    rx_xfer[0].src_addr = (uint32_t)DMA_ADDR_I2S_RDR;
    rx_xfer[0].dst_addr = buf_addr;
    rx_xfer[0].nbytes   = buf_bytes;

    uint32_t num = bflb_dma_channel_lli_reload(dma_rx, rx_pool, 4, rx_xfer, 1);
    bflb_dma_channel_lli_link_head(dma_rx, rx_pool, num);
    g_rx_done = 0;
    bflb_dma_channel_start(dma_rx);
    bflb_i2s_feature_control(i2s0, I2S_CMD_DATA_ENABLE, I2S_CMD_DATA_ENABLE_RX);
}

bool audio_rx_done(void)
{
    if (g_rx_done) {
        g_rx_done = 0;
        return true;
    }
    return false;
}

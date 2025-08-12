#include "board.h"
#include "bflb_mtimer.h"
#include "fatfs/fatfs_utils.h"
#include <string.h>
#include "lvgl.h"
#include "log.h"

/* 分块大小，4 KB */
#define WAV_HEADER_SIZE   44
#define WAV_CHUNK_SIZE    (4 * 1024)

#define IMG_CHUNK_SIZE 4096
static uint8_t tmp[IMG_CHUNK_SIZE] __attribute__((aligned(64)));

FRESULT filesystem_init(void)
{
    board_sdh_gpio_init();
    fatfs_sdh_driver_register();
    if (f_mount(&fs, FS_MOUNT_POINT, 1) != FR_OK) {
        printf("[FS] mount failed\r\n");
        while (1) bflb_mtimer_delay_ms(500);
    }
    printf("[FS] mount ok\r\n");
}

FRESULT wav_load(const char *path, int16_t **pcm_data, UINT *pcm_len)
{
    FIL file;
    UINT br;
    FRESULT res = f_open(&file, path, FA_READ);
    if (res != FR_OK) {
        *pcm_data = NULL;
        *pcm_len  = 0;
        return res;
    }

    /* 获取文件大小并检查 */
    FSIZE_t fsize = f_size(&file);
    if (fsize <= WAV_HEADER_SIZE) {
        f_close(&file);
        *pcm_data = NULL;
        *pcm_len  = 0;
        return FR_INVALID_OBJECT;
    }

    /* 计算 PCM 数据长度并对齐到 2 字节 */
    UINT data_bytes = (UINT)(fsize - WAV_HEADER_SIZE) & ~1U;
    *pcm_len = data_bytes;

    /* 申请 PSRAM/堆内存 */
    int16_t *buf = pvPortMalloc(data_bytes);
    if (!buf) {
        f_close(&file);
        *pcm_data = NULL;
        *pcm_len  = 0;
        return FR_NOT_ENOUGH_CORE;
    }
    // 打印地址
    LOG_I("[AUDIO] PCM 数据缓冲区地址: %p, 大小: %u 字节\r\n", buf, data_bytes);

    /* 跳过 WAV 头部 */
    res = f_lseek(&file, WAV_HEADER_SIZE);
    if (res != FR_OK) {
        f_close(&file);
        vPortFree(buf);
        *pcm_data = NULL;
        *pcm_len  = 0;
        return res;
    }

    /* 分块读取 */
    UINT offset = 0;
    static uint8_t tmp[WAV_CHUNK_SIZE];
    while (offset < data_bytes) {
        UINT chunk = (data_bytes - offset > WAV_CHUNK_SIZE)
                        ? WAV_CHUNK_SIZE
                        : (data_bytes - offset);

        res = f_read(&file, tmp, chunk, &br);
        if (res != FR_OK) {
            f_close(&file);
            vPortFree(buf);
            *pcm_data = NULL;
            *pcm_len  = 0;
            return res;
        }

        /* 拷贝到目标缓冲区 */
        memcpy((uint8_t*)buf + offset, tmp, br);
        /* 未满时填充静音 */
        if (br < chunk) {
            memset((uint8_t*)buf + offset + br, 0, chunk - br);
        }
        offset += br;
    }

    f_close(&file);
    *pcm_data = buf;
    return FR_OK;
}

void wav_free(int16_t *pcm_data)
{
    if (pcm_data) {
        vPortFree(pcm_data);
    }
}

FRESULT img_load(const char *path,
                 uint16_t width,
                 uint16_t height,
                 lv_img_dsc_t **img_dsc)
{
    FIL file;
    UINT br;
    const uint32_t expect_size = (uint32_t)width * height * 2;   /* RGB565 */

    /* ---------- 打开文件 ---------- */
    FRESULT res = f_open(&file, path, FA_READ);
    if (res != FR_OK) { *img_dsc = NULL; return res; }

    if (f_size(&file) != expect_size) {
        LOG_E("[IMG] 大小不匹配: %s 应为 %u 字节，实际 %u 字节",
              path, expect_size, f_size(&file));
        f_close(&file);
        return FR_INVALID_OBJECT;
    }

    /* ---------- 申请连续内存 ----------
     *  | lv_img_dsc_t | 像素数据 |
     *  像素数据放 PSRAM，描述符与其在一块方便一次 free
     */
    uint8_t *buf = pvPortMalloc(expect_size + sizeof(lv_img_dsc_t));
    if (!buf) { f_close(&file); return FR_NOT_ENOUGH_CORE; }

    lv_img_dsc_t *dsc = (lv_img_dsc_t *)buf;
    uint8_t *img_data = buf + sizeof(lv_img_dsc_t);

    /* ---------- 分块读取 ---------- */
    uint32_t offset = 0;
    while (offset < expect_size) {
        UINT chunk = (expect_size - offset > IMG_CHUNK_SIZE)
                       ? IMG_CHUNK_SIZE
                       : (expect_size - offset);

        res = f_read(&file, tmp, chunk, &br);
        if (res != FR_OK || br == 0) {     /* 读失败或 EOF */
            vPortFree(buf);
            f_close(&file);
            return (res == FR_OK) ? FR_INT_ERR : res;
        }

        memcpy(img_data + offset, tmp, br);
        offset += br;
    }
    f_close(&file);

    /* ---------- 填写 LVGL 描述符 ---------- */
    dsc->header.always_zero = 0;
    dsc->header.cf          = LV_IMG_CF_TRUE_COLOR;
    dsc->header.w           = width;
    dsc->header.h           = height;
    dsc->data_size          = expect_size;
    dsc->data               = img_data;

    *img_dsc = dsc;
    return FR_OK;
}

void img_free(lv_img_dsc_t *img_dsc)
{
    if (img_dsc) { vPortFree(img_dsc); }
}

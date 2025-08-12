#ifndef FATFS_UTILS_H
#define FATFS_UTILS_H

#include "fatfs_diskio_register.h"
#include "ff.h"
#include <FreeRTOS.h>
#include "semphr.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "lvgl.h"

#define FS_MOUNT_POINT    ("/sd")
#define FS_WORKBUF_WORDS  (4096)


FATFS fs;

FRESULT filesystem_init(void);

FRESULT wav_load(const char *path, int16_t **pcm_data, UINT *pcm_len);
/** 释放 wav_load 分配的 PCM 数据 */
void wav_free(int16_t *pcm_data);

/**
 *  从 FatFS 读取一张 RGB565 裸图
 *  @param path   文件路径，如 "/sd/images/logo.raw"
 *  @param width  图像宽度（像素）
 *  @param height 图像高度（像素）
 *  @param img_dsc 返回的描述符，成功后用 img_free 释放
 */

FRESULT img_load(const char *path,
                 uint16_t width,
                 uint16_t height,
                 lv_img_dsc_t **img_dsc);

/** 释放 img_load 分配的图像描述符 */
void img_free(lv_img_dsc_t *img_dsc);

extern SemaphoreHandle_t fs_mutex;

#endif /* FATFS_UTILS_H */
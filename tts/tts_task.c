#include "tts_task.h"
#include "https.h"              /* https_request() 复用 */
#include "bl_https.h"
#include "bflb_mtimer.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "log.h"
#include "cJSON_Utils.h"
#include "audio/audio_init/audio_init.h"

#define DBG_TAG "TTS"
#define MAX_TTS_SEC      30
#define MAX_WAV_BYTES   (32000*MAX_TTS_SEC)

static QueueHandle_t s_tts_queue = NULL;

static const char *HOST  = "api.siliconflow.cn";
static const uint16_t PORT = 443;
static const char *TOKEN = "换成你的token喵";

/* ---------- 拼 JSON ---------- */
static char *build_json(const char *text)
{
    cJSON *root   = cJSON_CreateObject();
    cJSON *voices = NULL;

    cJSON_AddStringToObject(root,"model","FunAudioLLM/CosyVoice2-0.5B");
    cJSON_AddStringToObject(root,"input", text);
    cJSON_AddStringToObject(root,"voice",
                            "speech:herta:vf9ddvj9mg:saveogntwpmkihlhfkpb");
    cJSON_AddStringToObject(root,"response_format","wav");
    cJSON_AddNumberToObject(root,"sample_rate",16000);
    cJSON_AddBoolToObject  (root,"stream",false);
    cJSON_AddNumberToObject(root,"speed",1);
    cJSON_AddNumberToObject(root,"gain",0);

    char *js = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return js;
}

/* ---------- 播放一段 RIFF WAV（16kHz / 16bit / 1ch） ---------- */
static void play_wav(uint8_t *wav, uint32_t bytes)
{
    if (bytes < 44 || memcmp(wav,"RIFF",4) != 0)
    {
        LOG_E("TTS: 非标准 WAV？ size=%u", bytes);
        return;
    }

    uint32_t pcm_off = 44;               /* 朴素跳过头 44 B */
    uint32_t pcm_bytes = bytes - pcm_off;

    /* 单声道变双声道：左=右复制（音量中规中矩）*/
    int16_t *mono = (int16_t*)(wav + pcm_off);
    uint32_t frames = pcm_bytes / 2;     /* 2 B/样本 */

    int16_t *stereo = pvPortMalloc(frames * 4);      /* *2 */
    if (!stereo)
    {
        LOG_E("TTS: pvPortMalloc stereo 失败");
        return;
    }
    for (uint32_t i=0;i<frames;i++)
    {
        stereo[i*2] = stereo[i*2+1] = mono[i];
    }

    LOG_I("TTS: >>> 开始播放 (%u frames)", frames);
    audio_dma_start((uint32_t)stereo, frames*4);

    while (audio_is_playing()) vTaskDelay(pdMS_TO_TICKS(10));

    vPortFree(stereo);
    LOG_I("TTS: <<< 播放结束");
}

/* ---------- TTS 主体 ---------- */
static void tts_task_core(const char *text)
{
    TickType_t t0 = xTaskGetTickCount();
    char *json = build_json(text);
    TickType_t t1 = xTaskGetTickCount();

    char *req = pvPortMalloc(strlen(json)+256);
    sprintf(req,
        "POST /v1/audio/speech HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Authorization: Bearer %s\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n\r\n%s",
        HOST,TOKEN,strlen(json),json);

    uint8_t *resp = pvPortMalloc(MAX_WAV_BYTES);
    int resp_len  = MAX_WAV_BYTES;

    LOG_I("TTS: 建 JSON %lu ms, 发送…", (t1-t0));
    TickType_t t2 = xTaskGetTickCount();

    int sc = https_request(HOST,PORT,(uint8_t*)req,strlen(req),resp,&resp_len);
    TickType_t t3 = xTaskGetTickCount();

    LOG_I("TTS: HTTP %d, %u B, 总耗时 %lu ms",
         sc, resp_len, (t3-t2));

    if (sc==200 && resp_len>0)
    {
        audio_hw_init();            /* 确保硬件就绪（幂等） */
        play_wav(resp, resp_len);
    }

    vPortFree(resp);
    vPortFree(req);
    vPortFree(json);
}

/* ---------- 任务 & 队列 ---------- */
void tts_task(void *arg)
{
    (void)arg;
    s_tts_queue = xQueueCreate(4, sizeof(char*));

    LOG_I("TTS: ready");

    char *txt = NULL;
    while (1)
    {
        if (xQueueReceive(s_tts_queue,&txt,portMAX_DELAY)==pdTRUE)
        {
            tts_task_core(txt);
            vPortFree(txt);
        }
    }
}

int tts_task_send(const char *text)
{
    if (!s_tts_queue || !text) return -1;

    char *cpy = pvPortMalloc(strlen(text)+1);
    strcpy(cpy,text);

    if (xQueueSend(s_tts_queue,&cpy,0)!=pdTRUE)
    {
        vPortFree(cpy);
        return -1;
    }
    return 0;
}

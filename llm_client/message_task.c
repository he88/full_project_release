#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "message_task.h"
#include "bl_https.h"       // 内含 cmd_https_test 等声明；实际只用到 https_request()
#include "log.h"
#include "wifi_manager/wifi_task.h"      // 里面有 extern volatile uint32_t wifi_state;
#include "https.h"          // 里面有 https_request()
#include "bflb_mtimer.h"    // xTaskGetTickCount() 等
#include "cJSON_Utils.h"

#include "ui/chat_ui.h"  // chat_ui_is_active() 等

extern int tts_task_send(const char *text);

static QueueHandle_t s_message_task_queue = NULL;
typedef struct {
    char       *text;
    msg_mode_t  mode;
} message_item_t;

static const char *DEEPSEEK_HOST = "api.siliconflow.cn";
static const uint16_t DEEPSEEK_PORT = 443;
static const char *AUTH_BEARER_TOKEN = "sk-kghppqsomhaugrxxhfxwpcvnscshrnronzdozkvtlquixkkk";

/* 
 * 该函数用于发送给 deepseek-ai 的 JSON 拼装。
 * user_text 就是你希望发送的用户问题文本。
 * 返回值：动态分配的字符串指针，需要用 free() 释放。
 */
static char *build_deepseek_json(const char *user_text, msg_mode_t mode)
{
    /* 根对象 */
    cJSON *root = cJSON_CreateObject();
    if (!root) return NULL;

    /* 固定字段 --------------------------------------------------*/
    cJSON_AddStringToObject(root, "model", "deepseek-ai/DeepSeek-V3");

    /* 消息数组 [{"role":"user","content": user_text}] */
    cJSON *messages = cJSON_AddArrayToObject(root, "messages");

    const char *sys_prompt_chat = "你将扮演崩坏星穹铁道的角色：黑塔，和我进行对话。请注意，在对话过程中，你的回复不能太长，不能超过200个字。在对话过程中，不用带上神态描述。错误示范：“(歪头)***回复内容***”；正确示范：“***回复内容***”。黑塔女士人物设定：天才俱乐部成员，人类，女性，可爱。身为湛蓝星智商最高的人类，只做自己感兴趣的事，一旦失去兴趣就立刻走人。";
    const char *sys_prompt_dict = "你在扮演英文词典的角色。接下来输入的是一个英文单词或词组，你需要用中文给出这个单词或词组的意思、例句。不要回复任何多余内容，仅输出单词或词组的意思、例句";

    cJSON *msg_system = cJSON_CreateObject();
    cJSON_AddStringToObject(msg_system, "role", "system");
    cJSON_AddStringToObject(msg_system, "content", (mode == MSG_DICT) ? sys_prompt_dict : sys_prompt_chat);

    cJSON_AddItemToArray(messages, msg_system);

    cJSON *msg_user = cJSON_CreateObject();
    cJSON_AddStringToObject(msg_user, "role", "user");
    cJSON_AddStringToObject(msg_user, "content", user_text);
    cJSON_AddItemToArray(messages, msg_user);

    /* 其余超参数 */
    cJSON_AddBoolToObject  (root, "stream",          false);
    cJSON_AddNumberToObject(root, "max_tokens",      512);
    cJSON_AddNullToObject  (root, "stop");
    cJSON_AddNumberToObject(root, "temperature",     0.7);
    cJSON_AddNumberToObject(root, "top_p",           0.7);
    cJSON_AddNumberToObject(root, "top_k",           50);
    cJSON_AddNumberToObject(root, "frequency_penalty", 0.5);
    cJSON_AddNumberToObject(root, "n",               1);

    /* response_format: {"type":"text"} */
    cJSON *resp_fmt = cJSON_AddObjectToObject(root, "response_format");
    cJSON_AddStringToObject(resp_fmt, "type", "text");

    /* tools 列表（照抄你原来的结构） */
    cJSON *tools   = cJSON_AddArrayToObject(root, "tools");
    cJSON *tool0   = cJSON_CreateObject();
    cJSON_AddStringToObject(tool0, "type", "function");
    cJSON *func0   = cJSON_AddObjectToObject(tool0, "function");
    cJSON_AddStringToObject(func0, "description", "<string>");
    cJSON_AddStringToObject(func0, "name",        "<string>");
    cJSON_AddItemToObject  (func0, "parameters",  cJSON_CreateObject());
    cJSON_AddBoolToObject  (func0, "strict",      false);
    cJSON_AddItemToArray   (tools, tool0);

    /* 序列化 -> char*，并在最后记得 cJSON_Delete(root) */
    char *json_str = cJSON_PrintUnformatted(root);  /* malloc 出来的 */
    cJSON_Delete(root);
    return json_str;        /* 调用者 free() */
}



/*----------------------------------------------------------------
 * 在响应 JSON 里找 choices[0].message.content 并打印
 *----------------------------------------------------------------*/
static void print_content_field(const char *json, msg_mode_t mode)
{
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        printf("JSON parse fail: %s\r\n", cJSON_GetErrorPtr());
        return;
    }

    cJSON *choices  = cJSON_GetObjectItem(root, "choices");
    cJSON *choice0  = cJSON_IsArray(choices) ? cJSON_GetArrayItem(choices, 0) : NULL;
    cJSON *message  = choice0 ? cJSON_GetObjectItem(choice0, "message") : NULL;
    cJSON *content  = message ? cJSON_GetObjectItem(message, "content") : NULL;

    if (cJSON_IsString(content)) {
        const char *raw = content->valuestring;
        size_t raw_len  = strlen(raw);

        /* 1. 申请同样长度的缓冲区够用了 */
        char *clean = (char *)malloc(raw_len + 1);
        if (!clean) {
            printf("malloc fail\r\n");
            cJSON_Delete(root);
            return;
        }

        /* 2. 复制时过滤 '\n' 和 '\r' */
        size_t j = 0;
        for (size_t i = 0; i < raw_len; ++i) {
            if (raw[i] != '\n' && raw[i] != '\r') {
                clean[j++] = raw[i];
            }
        }
        clean[j] = '\0';

        /* 3. 打印结果（注意用 \r\n 结束，避免串口残行） */
        printf("content: %s\r\n", clean);

        /* 4. 更新 UI */
        (mode == MSG_DICT) ? dict_ui_set_answer(clean) : chat_ui_set_bot(clean);

        if (tts_task_send(clean)!=0)
            LOG_W("[message_task] ⛔ TTS 队列满了，丢弃");

        free(clean);
    } else {
        printf("No content field found.\r\n");
    }

    cJSON_Delete(root);
}


/**
 * @brief 核心的 HTTPS 请求函数
 *
 * @param user_text [in]  用户要发送的文本
 */
static void message_task_do_request(const char *user_text, msg_mode_t mode)
{
    int status_code;
    uint32_t start_time, stop_time;

    /* 1. 根据 user_text 构造 JSON */
    char *json_str = build_deepseek_json(user_text, mode);
    if (!json_str) {
        LOG_E("build_deepseek_json fail\r\n");
        return;
    }

    /* 2. 拼装 HTTP(s) 请求头 + body */
    /* 最终会发往 api.siliconflow.cn/v1/chat/completions */
    char *send_buf = (char *)malloc(2048);  // 多留一些空间
    if (!send_buf) {
        LOG_E("malloc fail for send_buf\r\n");
        free(json_str);
        return;
    }

    /* HTTP 协议格式同 test_1 */
    snprintf(send_buf, 2048,
        "POST /v1/chat/completions HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Authorization: Bearer %s\r\n"
        "Content-Type: application/json\r\n"
        "Accept-Encoding: identity\r\n"
        "Content-Length: %zu\r\n"
        "\r\n"
        "%s",
        DEEPSEEK_HOST,
        AUTH_BEARER_TOKEN,
        strlen(json_str),
        json_str
    );

    /* 3. 分配响应缓冲区 */
    uint8_t *resp_buf = (uint8_t *)malloc(16 * 1024);
    if (!resp_buf) {
        LOG_E("malloc fail for resp_buf\r\n");
        free(json_str);
        free(send_buf);
        return;
    }
    int resp_len = 16 * 1024;

    /* 4. 发起 https_request */
    start_time = xTaskGetTickCount();
    status_code = https_request(DEEPSEEK_HOST,
                                DEEPSEEK_PORT,
                                (uint8_t *)send_buf,
                                strlen(send_buf),
                                resp_buf,
                                &resp_len);
    stop_time = xTaskGetTickCount();

    LOG_I("[message_task] total time: %lu ms\r\n", (stop_time - start_time));
    LOG_I("[message_task] status_code %d, resp_len %d\r\n", status_code, resp_len);

    if (resp_len > 0 && resp_len < (16 * 1024)) {
        resp_buf[resp_len] = '\0';  // 确保是字符串
        // LOG_I("[message_task] resp body: %s\r\n", resp_buf);
        // printf("[message_task] resp body:\r\n%s\r\n", resp_buf);
        print_content_field((const char *)resp_buf, mode);

    }

    free(resp_buf);
    free(send_buf);
    free(json_str);
}

/**
 * @brief 对外接口：初始化 message_task
 */
void message_task_queue_init(void)
{
    if (s_message_task_queue == NULL) {
        s_message_task_queue = xQueueCreate(MESSAGE_TASK_QUEUE_LENGTH, sizeof(message_item_t));
        if (s_message_task_queue == NULL) {
            LOG_E("Create message_task_queue fail\r\n");
        }
    }
}

/**
 * @brief 消息任务主函数
 *  - 从队列里取用户文本
 *  - 检查 Wi-Fi 是否连上
 *  - 发起 https
 */
void message_task(void *arg)
{
    message_task_queue_init();
    message_item_t item;

    while (1) {
        /* 从队列中取消息（阻塞直到有消息） */
        if (xQueueReceive(s_message_task_queue, &item, portMAX_DELAY) == pdTRUE) {
            /* 如果取到文本，先检查 wifi 是否连上 */
            if (wifi_state == 0) {
                LOG_I("[message_task] wifi not connected\r\n");
            } else {
                LOG_I("[message_task] got text from queue: %s\r\n", item.text);
                /* 发起请求 */
                message_task_do_request(item.text, item.mode);
            }

            /* text_buf 是在 message_task_send 中分配的，需要释放 */
            free(item.text);
            item.text = NULL;
        }
    }
}


/**
 * @brief 对外接口：把用户的文本发送到队列
 *
 * @return 0 成功；-1 失败（如队列满等）
 */
int message_task_send_ex(const char *text, msg_mode_t mode)
{
    if (!text) {
        return -1;
    }

    /* 在这里拷贝一份 text。因为队列只能存指针，需要自己 malloc */
    char *copy_str = (char *)malloc(strlen(text) + 1);
    if (!copy_str) {
        LOG_E("malloc fail in message_task_send\r\n");
        return -1;
    }
    strcpy(copy_str, text);

    message_item_t item = { .text = copy_str, .mode = mode };
    if (xQueueSend(s_message_task_queue, &item, (TickType_t)0) != pdTRUE) {
        /* 如果队列满了，就释放刚刚分配的内存 */
        free(copy_str);
        LOG_E("message_task_queue is full\r\n");
        return -1;
    }

    return 0;
}

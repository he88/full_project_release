#pragma once
/**
 * BLE 协议栈 + 心率 Client 任务
 * 在 main.c → system_init_task() 里用 xTaskCreate 直接建即可
 */
void ble_stack_task(void *pvParameters);
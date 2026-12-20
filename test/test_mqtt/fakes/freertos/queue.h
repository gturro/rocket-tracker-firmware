#pragma once

#include <freertos/FreeRTOS.h>
#include <cstddef>

struct FakeQueue;
using QueueHandle_t = FakeQueue*;
QueueHandle_t xQueueCreate(UBaseType_t length, std::size_t itemSize);
BaseType_t xQueueSend(QueueHandle_t queue, const void* item, unsigned timeout);
BaseType_t xQueueReceive(QueueHandle_t queue, void* item, unsigned timeout);
void vQueueDelete(QueueHandle_t queue);

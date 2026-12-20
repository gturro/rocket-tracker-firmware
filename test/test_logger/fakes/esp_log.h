#pragma once

enum class FakeEspLevel { Debug, Info, Warning, Error };
void fakeEspLog(FakeEspLevel level, const char* tag, const char* format, ...);

#define ESP_LOGD(tag, format, ...) fakeEspLog(FakeEspLevel::Debug, tag, format, __VA_ARGS__)
#define ESP_LOGI(tag, format, ...) fakeEspLog(FakeEspLevel::Info, tag, format, __VA_ARGS__)
#define ESP_LOGW(tag, format, ...) fakeEspLog(FakeEspLevel::Warning, tag, format, __VA_ARGS__)
#define ESP_LOGE(tag, format, ...) fakeEspLog(FakeEspLevel::Error, tag, format, __VA_ARGS__)

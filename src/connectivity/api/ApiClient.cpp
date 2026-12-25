#include "ApiClient.h"

#include <HTTPClient.h>
#include <Stream.h>
#include <cstdio>
#include <cstring>

namespace {

constexpr size_t effectiveBodyCapacity(size_t bufferCapacity) {
    return bufferCapacity > 0 ? bufferCapacity - 1 : 0;
}

class BoundedBodySink final : public Stream {
public:
    BoundedBodySink(char* buffer, size_t maxPayloadBytes)
        : buffer_(buffer), maxPayloadBytes_(maxPayloadBytes) {}

    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}

    size_t write(uint8_t value) override {
        return write(&value, 1);
    }

    size_t write(const uint8_t* data, size_t length) override {
        if (buffer_ == nullptr || maxPayloadBytes_ == 0 ||
            length > maxPayloadBytes_ - length_) {
            tooLarge_ = true;
            return 0;
        }

        memcpy(buffer_ + length_, data, length);
        length_ += length;
        return length;
    }

    using Print::write;

    size_t length() const { return length_; }
    bool tooLarge() const { return tooLarge_; }

private:
    char* buffer_;
    size_t maxPayloadBytes_;
    size_t length_ = 0;
    bool tooLarge_ = false;
};

const char* routeFor(ApiClient::Operation operation) {
    switch (operation) {
        case ApiClient::Operation::NextLaunch:
            return "/api/v1/launches/next/compact";
        case ApiClient::Operation::RocketConfigurations:
            return "/api/v1/rocket-configurations";
        case ApiClient::Operation::Heartbeat:
            return "/api/v1/devices/";
        case ApiClient::Operation::DeviceConfig:
            return "/api/v1/devices/config";
    }
    return nullptr;
}

bool appendEncodedSegment(char* output, size_t capacity, const char* value) {
    static constexpr char hex[] = "0123456789ABCDEF";
    size_t used = 0;

    for (const uint8_t* cursor = reinterpret_cast<const uint8_t*>(value);
         *cursor != '\0';
         ++cursor) {
        const uint8_t character = *cursor;
        const bool unreserved =
            (character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') ||
            character == '-' || character == '.' ||
            character == '_' || character == '~';
        const size_t encodedLength = unreserved ? 1 : 3;
        if (used + encodedLength >= capacity) {
            return false;
        }

        if (unreserved) {
            output[used++] = static_cast<char>(character);
        } else {
            output[used++] = '%';
            output[used++] = hex[character >> 4];
            output[used++] = hex[character & 0x0F];
        }
    }

    output[used] = '\0';
    return used != 0;
}

}  // namespace

bool ApiClient::begin(WiFiClientSecure& networkClient,
                      const char* baseUrl,
                      const char* token,
                      uint32_t timeoutMs) {
    if (task_ != nullptr || baseUrl == nullptr || token == nullptr ||
        std::strncmp(baseUrl, "https://", 8) != 0 ||
        strnlen(token, 44) != 43 || timeoutMs == 0 ||
        timeoutMs > kMaxTimeoutMs) {
        return false;
    }
    for (size_t i = 0; i < 43; ++i) {
        const char c = token[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) {
            return false;
        }
    }

    const size_t baseUrlLength = strnlen(baseUrl, kMaxBaseUrlLength);
    if (baseUrlLength == 0 || baseUrlLength >= kMaxBaseUrlLength) {
        return false;
    }

    memcpy(baseUrl_, baseUrl, baseUrlLength + 1);
    size_t trimmedLength = baseUrlLength;
    while (trimmedLength > 0 && baseUrl_[trimmedLength - 1] == '/') {
        baseUrl_[--trimmedLength] = '\0';
    }
    if (trimmedLength == 0) {
        return false;
    }

    networkClient_ = &networkClient;
    token_ = token;
    timeoutMs_ = timeoutMs;
    requestQueue_ = xQueueCreate(1, sizeof(Request));
    resultMutex_ = xSemaphoreCreateMutex();
    if (requestQueue_ == nullptr || resultMutex_ == nullptr) {
        if (requestQueue_ != nullptr) {
            vQueueDelete(requestQueue_);
            requestQueue_ = nullptr;
        }
        if (resultMutex_ != nullptr) {
            vSemaphoreDelete(resultMutex_);
            resultMutex_ = nullptr;
        }
        return false;
    }

    if (xTaskCreate(taskEntry, "api-client", kTaskStackBytes, this, 1, &task_) != pdPASS) {
        vQueueDelete(requestQueue_);
        vSemaphoreDelete(resultMutex_);
        requestQueue_ = nullptr;
        resultMutex_ = nullptr;
        task_ = nullptr;
        return false;
    }

    return true;
}

bool ApiClient::requestNextLaunch() {
    return enqueue(Operation::NextLaunch);
}

bool ApiClient::requestRocketConfigurations() {
    return enqueue(Operation::RocketConfigurations);
}

bool ApiClient::requestDeviceConfig() {
    return enqueue(Operation::DeviceConfig);
}

bool ApiClient::postHeartbeat(const char* deviceId) {
    if (deviceId == nullptr || deviceId[0] == '\0' ||
        strnlen(deviceId, sizeof(Request::deviceId)) >= sizeof(Request::deviceId)) {
        return false;
    }
    return enqueue(Operation::Heartbeat, deviceId);
}

bool ApiClient::consumeResult(Operation operation, ResultHandler handler, void* context) {
    if (resultMutex_ == nullptr || handler == nullptr ||
        xSemaphoreTake(resultMutex_, 0) != pdTRUE) {
        return false;
    }

    if (!resultAvailable_ || result_.operation != operation) {
        xSemaphoreGive(resultMutex_);
        return false;
    }

    handler(context, result_, responseBody_);
    resultAvailable_ = false;
    busy_ = false;
    xSemaphoreGive(resultMutex_);
    return true;
}

bool ApiClient::isBusy() const {
    if (resultMutex_ == nullptr ||
        xSemaphoreTake(resultMutex_, 0) != pdTRUE) {
        return true;
    }

    const bool busy = busy_;
    xSemaphoreGive(resultMutex_);
    return busy;
}

bool ApiClient::enqueue(Operation operation, const char* deviceId) {
    if (requestQueue_ == nullptr || resultMutex_ == nullptr ||
        xSemaphoreTake(resultMutex_, 0) != pdTRUE) {
        return false;
    }

    if (busy_ || resultAvailable_) {
        xSemaphoreGive(resultMutex_);
        return false;
    }

    Request request = {};
    request.operation = operation;
    if (deviceId != nullptr) {
        memcpy(request.deviceId, deviceId, strlen(deviceId) + 1);
    }

    busy_ = true;
    if (xQueueSend(requestQueue_, &request, 0) != pdTRUE) {
        busy_ = false;
        xSemaphoreGive(resultMutex_);
        return false;
    }
    xSemaphoreGive(resultMutex_);
    return true;
}

void ApiClient::taskEntry(void* context) {
    static_cast<ApiClient*>(context)->run();
}

void ApiClient::run() {
    Request request = {};
    for (;;) {
        if (xQueueReceive(requestQueue_, &request, portMAX_DELAY) == pdTRUE) {
            execute(request);
        }
    }
}

void ApiClient::execute(const Request& request) {
    Result completed = {};
    completed.operation = request.operation;

    char path[384] = {};
    const char* route = routeFor(request.operation);
    bool pathReady = route != nullptr;

    if (pathReady && request.operation == Operation::Heartbeat) {
        char encodedDeviceId[sizeof(request.deviceId) * 3] = {};
        pathReady = appendEncodedSegment(
            encodedDeviceId, sizeof(encodedDeviceId), request.deviceId);
        if (pathReady) {
            const int pathLength = snprintf(path, sizeof(path), "%s%s/heartbeat",
                                            route, encodedDeviceId);
            pathReady = pathLength >= 0 &&
                        pathLength < static_cast<int>(sizeof(path));
        }
    } else if (pathReady) {
        const int pathLength = snprintf(path, sizeof(path), "%s", route);
        pathReady = pathLength >= 0 &&
                    pathLength < static_cast<int>(sizeof(path));
    }

    char url[kMaxBaseUrlLength + sizeof(path)] = {};
    const int urlLength = pathReady
                              ? snprintf(url, sizeof(url), "%s%s", baseUrl_, path)
                              : -1;
    if (urlLength < 0 || urlLength >= static_cast<int>(sizeof(url))) {
        completed.transportError = true;
    } else {
        HTTPClient http;
        http.setConnectTimeout(timeoutMs_);
        http.setTimeout(timeoutMs_);
        http.setReuse(false);
        http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

        if (!http.begin(*networkClient_, url)) {
            completed.transportError = true;
        } else {
            http.addHeader("Authorization", String("Bearer ") + token_);
            const int status = request.operation == Operation::Heartbeat
                                   ? http.POST("")
                                   : http.GET();
            if (status < 0) {
                completed.transportError = true;
            } else {
                completed.httpStatus = status;
                if (status == HTTP_CODE_NO_CONTENT) {
                    // HTTP 204 explicitly has no response body.
                    completed.bodyLength = 0;
                } else {
                    const size_t internalMaxPayload =
                        effectiveBodyCapacity(sizeof(responseBody_));
                    const size_t allowedPayload =
                        kMaxResponseBytes < internalMaxPayload
                            ? kMaxResponseBytes
                            : internalMaxPayload;

                    const int contentLength = http.getSize();

                    if (contentLength > static_cast<int>(allowedPayload)) {
                        completed.responseTooLarge = true;
                    } else {
                        BoundedBodySink sink(responseBody_, allowedPayload);
                        const int written = http.writeToStream(&sink);

                        completed.responseTooLarge = sink.tooLarge();
                        completed.bodyLength = completed.responseTooLarge
                                                ? 0
                                                : sink.length();

                        if (written < 0 && !completed.responseTooLarge) {
                            completed.transportError = true;
                            completed.bodyLength = 0;
                        }
                    }
                }
            }
            http.end();
        }
    }

    if (xSemaphoreTake(resultMutex_, portMAX_DELAY) == pdTRUE) {
        result_ = completed;
        if (completed.responseTooLarge || completed.transportError ||
            sizeof(responseBody_) == 0) {
            if (sizeof(responseBody_) > 0) {
                responseBody_[0] = '\0';
            }
            result_.bodyLength = 0;
        } else {
            const size_t safeIndex =
                result_.bodyLength < sizeof(responseBody_)
                    ? result_.bodyLength
                    : sizeof(responseBody_) - 1;
            responseBody_[safeIndex] = '\0';
            result_.bodyLength = safeIndex;
        }
        resultAvailable_ = true;
        xSemaphoreGive(resultMutex_);
    }
}
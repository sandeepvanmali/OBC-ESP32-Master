#pragma once

#ifdef ARDUINO_ARCH_ESP32
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

inline SemaphoreHandle_t captureQueueMutex()
{
    static StaticSemaphore_t storage;
    static SemaphoreHandle_t mutex = xSemaphoreCreateMutexStatic(&storage);
    return mutex;
}
#endif

class CaptureQueueGuard
{
public:
    CaptureQueueGuard()
    {
#ifdef ARDUINO_ARCH_ESP32
        xSemaphoreTake(captureQueueMutex(), portMAX_DELAY);
#endif
    }

    ~CaptureQueueGuard()
    {
#ifdef ARDUINO_ARCH_ESP32
        xSemaphoreGive(captureQueueMutex());
#endif
    }

    CaptureQueueGuard(const CaptureQueueGuard &) = delete;
    CaptureQueueGuard &operator=(const CaptureQueueGuard &) = delete;
};

// Access only while holding CaptureQueueGuard.
inline bool &captureQueueBlocked()
{
    static bool blocked = false;
    return blocked;
}

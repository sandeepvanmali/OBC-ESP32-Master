#include "src/config.h"
#include "src/capture_scratch.h"
#include "src/capture_sync.h"
#include "src/master_buffer.h"
#include "src/master_fsm.h"
#include "src/scheduler.h"
#include "src/simulation.h"
#include "src/spi_bus.h"
#include "src/spi_transaction.h"
#include "src/uart_link.h"

#include <atomic>
#include <esp_heap_caps.h>

#if !defined(CONFIG_IDF_TARGET_ESP32) || ARDUINO_USB_CDC_ON_BOOT
#error "Select a classic ESP32 target with UART0 as Serial"
#endif

CaptureLog OBC_LOG;

namespace
{
constexpr uint8_t STATUS_ATTEMPTS = 3;
TaskHandle_t hostTask = nullptr;
std::atomic<bool> stopHost{false};
std::atomic<bool> hostFault{false};
bool ready = false;
bool capturing = false;

void reportHeap(const char *stage)
{
    constexpr auto caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    Serial.printf("%s: internal heap free=%u largest=%u min=%u bytes\n", stage,
                  static_cast<unsigned>(heap_caps_get_free_size(caps)),
                  static_cast<unsigned>(heap_caps_get_largest_free_block(caps)),
                  static_cast<unsigned>(heap_caps_get_minimum_free_size(caps)));
}

void hostWorker(void *)
{
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    while (!stopHost.load())
    {
        if (!serviceHost(getUartHostLink(), true))
        {
            hostFault.store(true);
            while (!stopHost.load())
                vTaskDelay(1);
            break;
        }

        // Poll the TX FIFO after a tick, or immediately on new queue work.
        ulTaskNotifyTake(pdTRUE, 1);
    }

    vTaskDelete(nullptr);
}

bool hasSpaceForRead(uint32_t bytes)
{
    const uint32_t start = millis();
    while (!hostFault.load() && !uartStopRequested())
    {
        {
            CaptureQueueGuard guard;
            if (masterBufferFree() >= bytes)
                return true;
        }

        if (millis() - start >= SPACE_WAIT_MS)
            break;
        vTaskDelay(1);
    }
    return false;
}

bool hardwareStatus(uint8_t slave, uint8_t channel, uint32_t &occupancy)
{
    for (uint8_t attempt = 0; attempt < STATUS_ATTEMPTS && !hostFault.load(); ++attempt)
        if (spiReadStatus(slave, channel, RESPONSE_WAIT_US, occupancy))
            return true;

    return false;
}

bool hardwareRead(uint8_t slave, uint8_t channel, uint32_t requested,
                  uint32_t &received)
{
    received = 0;
    if (requested == 0 || requested > CAPTURE_SCRATCH_CAPACITY ||
        !hasSpaceForRead(requested + MASTER_RECORD_HEADER_SIZE) || hostFault.load())
        return false;

    uint8_t header = 0;
    uint32_t actual = 0;
    if (!spiReadPayload(slave, channel, requested, capturePayloadScratch,
                        CAPTURE_SCRATCH_CAPACITY, RESPONSE_WAIT_US, actual, &header) ||
        actual != requested)
        return false;

    {
        CaptureQueueGuard guard;
        if (!enqueuePayloadWithHeader(header, capturePayloadScratch, actual))
            return false;
    }

    received = actual;
    xTaskNotifyGive(hostTask);
    return true;
}

void stopCapture()
{
    stopHost.store(true);
    {
        CaptureQueueGuard guard;
        captureQueueBlocked() = true;
    }
    ready = false;
    // Preserve the queued record and partial-write state. Reset for a new session.
}
}

void setup()
{
    if (!initializeUartLink())
        return;
    if (OPERATING_MODE != OperatingMode::Simulation && !initializeSPIBus(SPI_PINS))
    {
        Serial.println("SPI initialization failed. Verify board_config.h.");
        return;
    }

    if (OPERATING_MODE == OperatingMode::Diagnostic)
    {
        if (DIAGNOSTIC_SLAVE >= NUM_SLAVES || DIAGNOSTIC_CHANNEL >= CHANNELS_PER_SLAVE)
        {
            Serial.println("Invalid diagnostic slave or channel.");
            return;
        }
        ready = true;
        return;
    }

    reportHeap("Before capture allocations");
    if (!allocateMasterBuffer() || !allocateCaptureScratch())
    {
        reportHeap("Capture allocation failed");
        return;
    }
    initializeMasterBuffer();
    if (!testMasterBuffer())
    {
        Serial.println("Master FIFO self-test failed.");
        return;
    }

    initializeScheduler();
    if (OPERATING_MODE == OperatingMode::Simulation)
    {
        initializeSimulation();
        configureSchedulerTransport(simulatedStatusRequest, simulatedDataRequest, true);
        testProtocol();
    }
    else
    {
        configureSchedulerTransport(hardwareStatus, hardwareRead, false);
        captureQueueMutex();
        if (xTaskCreate(hostWorker, "uart_capture", HOST_STACK_BYTES, nullptr,
                        tskIDLE_PRIORITY + 1, &hostTask) != pdPASS)
        {
            reportHeap("UART worker creation failed");
            return;
        }
    }
    initializeMasterFSM();
    reportHeap("After capture allocations");
    ready = true;
    if (OPERATING_MODE == OperatingMode::Capture)
        Serial.println("Waiting for OBC START 1");
}

void loop()
{
    if (!ready)
    {
        delay(10);
        return;
    }

    if (OPERATING_MODE == OperatingMode::Diagnostic)
    {
        uint32_t occupancy = 0;
        if (hardwareStatus(DIAGNOSTIC_SLAVE, DIAGNOSTIC_CHANNEL, occupancy))
            Serial.printf("FPGA %u channel %u occupancy: %lu bytes\n",
                          DIAGNOSTIC_SLAVE, DIAGNOSTIC_CHANNEL,
                          static_cast<unsigned long>(occupancy));
        else
            Serial.println("STATUS failed");
        delay(1000);
        return;
    }

    if (OPERATING_MODE == OperatingMode::Simulation)
    {
        runMasterFSM();
        if (getMasterState() == MasterState::IDLE)
        {
            PayloadInfo info = {};
            while (masterBufferUsed() > 0)
                if (!dequeuePayload(info, capturePayloadScratch, CAPTURE_SCRATCH_CAPACITY))
                {
                    ready = false;
                    break;
                }
        }
        else if (getMasterState() == MasterState::ERROR)
            ready = false;
        return;
    }

    if (!capturing)
    {
        if (uartStartRequested())
        {
            startUartSession();
            capturing = true;
            xTaskNotifyGive(hostTask);
        }
        else
            delay(1);
        return;
    }

    if (hostFault.load() || uartStopRequested())
    {
        stopCapture();
        return;
    }

    runMasterFSM();
    if (hostFault.load() || getMasterState() == MasterState::ERROR)
        stopCapture();
    else if (getMasterState() == MasterState::IDLE)
        vTaskDelay(1);
}

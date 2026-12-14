#include "host_manager.h"
#include "capture_sync.h"

namespace
{
constexpr uint32_t TX_BUDGET = 8192;
uint8_t chunk[256];
uint32_t recordSize = 0;
uint32_t recordOffset = 0;
uint32_t chunkSize = 0;
uint32_t chunkOffset = 0;
bool communicationFault = false;
uint64_t transmittedBytes = 0;
uint64_t transmittedWireBytes = 0;
uint64_t transmittedRecords = 0;

bool fault()
{
    communicationFault = true;
    return false;
}
}

bool hostHasFault() { return communicationFault; }
bool hostHasPendingFrame() { return recordSize != 0; }
uint64_t hostTransmittedBytes() { return transmittedBytes; }
uint64_t hostTransmittedWireBytes() { return transmittedWireBytes; }
uint64_t hostTransmittedRecords() { return transmittedRecords; }

uint32_t hostRetainedPayloadBytes()
{
    // The staged chunk duplicates FIFO bytes. There is no payload retained
    // separately from masterBufferUsed().
    return 0;
}

bool serviceHost(const HostLink &link, bool allowData)
{
    if (communicationFault)
        return false;
    if (!link.connected || !link.writeBytes || !link.connected())
        return fault();
    if (!allowData)
        return true;

    uint32_t budget = TX_BUDGET;
    while (budget > 0)
    {
        {
            CaptureQueueGuard guard;
            if (captureQueueBlocked())
                return true;

            if (recordSize == 0)
            {
                if (masterBufferUsed() == 0)
                    return true;
                if (!peekMasterRecordSize(recordSize))
                    return fault();
            }

            if (chunkOffset == chunkSize)
            {
                const uint32_t remaining = recordSize - recordOffset;
                chunkSize = remaining < sizeof(chunk) ? remaining : sizeof(chunk);
                chunkOffset = 0;
                if (!copyMasterRecordBytes(recordSize, recordOffset, chunk, chunkSize))
                    return fault();
            }
        }

        const uint32_t available = chunkSize - chunkOffset;
        const uint32_t count = available < budget ? available : budget;
        const int written = link.writeBytes(chunk + chunkOffset, count);
        if (written < 0 || static_cast<uint32_t>(written) > count)
            return fault();
        if (written == 0)
            return true;

        chunkOffset += written;
        recordOffset += written;
        budget -= written;
        transmittedWireBytes += written;

        if (recordOffset == recordSize)
        {
            CaptureQueueGuard guard;
            if (!consumeMasterRecord(recordSize))
                return fault();

            transmittedBytes += recordSize - MASTER_RECORD_HEADER_SIZE;
            ++transmittedRecords;
            recordSize = recordOffset = chunkSize = chunkOffset = 0;
        }
    }

    return true;
}

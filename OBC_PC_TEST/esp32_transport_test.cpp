#include "host_manager.h"
#include "capture_scratch.h"
#include "capture_sync.h"
#include "spi_bus.h"
#include "spi_transaction.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

namespace
{
constexpr uint32_t MAX_LENGTH = CAPTURE_SCRATCH_CAPACITY;
std::vector<uint8_t> wire;
std::vector<uint8_t> pattern(MAX_LENGTH);
bool stalled = false;
bool connected() { return true; }

int partialWrite(const uint8_t *bytes, uint32_t count)
{
    if (stalled)
        return 0;
    count = std::min(count, 7u);
    wire.insert(wire.end(), bytes, bytes + count);
    return count;
}

int failedWrite(const uint8_t *, uint32_t) { return -1; }
const HostLink link = {connected, partialWrite};

bool selected = false;
unsigned selections = 0;
uint32_t responseOffset = 0;
bool wrongLength = false;
}

bool beginSlaveTransaction(uint8_t slaveID)
{
    assert(slaveID == 3 && !selected);
    selected = true;
    ++selections;
    return true;
}

void endSlaveTransaction()
{
    assert(selected);
    selected = false;
}

bool spiTransferBytes(const uint8_t *tx, uint8_t *rx, uint32_t length)
{
    assert(selected);
    if (selections == 1)
    {
        assert(tx && !rx && length == 3);
        assert(tx[0] == encodeCommand(3, 2, CMD_READ_DATA, 0));
        assert(tx[1] == 255 && tx[2] == 255);
    }
    else if (responseOffset == 0)
    {
        assert(selections == 2 && !tx && rx && length == 3);
        rx[0] = encodeResponseHeader(3, 2, ACK_OK, 3);
        rx[1] = 255;
        rx[2] = wrongLength ? 254 : 255;
        responseOffset += length;
    }
    else
    {
        assert(selections == 2 && !tx && rx && length == MAX_LENGTH);
        assert(responseOffset == 3);
        std::memcpy(rx, pattern.data(), length);
        responseOffset += length;
    }
    return true;
}

int main()
{
    for (uint32_t i = 0; i < MAX_LENGTH; ++i)
        pattern[i] = static_cast<uint8_t>(i ^ (i >> 8));

    assert(allocateMasterBuffer() && allocateCaptureScratch());
    assert(testMasterBuffer());

    // Move the ring cursor before inserting a full-capacity record, forcing wrap.
    PayloadInfo info = {};
    assert(enqueuePayload(0, 0, pattern.data(), 23));
    assert(dequeuePayload(info, capturePayloadScratch, MAX_LENGTH));

    uint32_t received = 0;
    uint8_t header = 0;
    assert(spiReadPayload(3, 2, MAX_LENGTH, capturePayloadScratch, MAX_LENGTH,
                          50, received, &header));
    assert(received == MAX_LENGTH && !selected && selections == 2);
    assert(responseOffset == MAX_LENGTH + 3 && header == 0xe3);
    assert(std::memcmp(capturePayloadScratch, pattern.data(), MAX_LENGTH) == 0);

    assert(enqueuePayloadWithHeader(header, capturePayloadScratch, received));
    assert(masterBufferFree() == 0);
    assert(!enqueuePayload(0, 0, pattern.data(), 1));

    stalled = true;
    assert(serviceHost(link, true));
    assert(hostHasPendingFrame() && hostTransmittedWireBytes() == 0);
    assert(masterBufferUsed() == MAX_LENGTH + 3 && wire.empty());

    stalled = false;
    assert(serviceHost(link, true));
    const size_t prefix = wire.size();
    assert(prefix > 0 && prefix < MAX_LENGTH && hostTransmittedRecords() == 0);
    assert(masterBufferFree() == 0);

    stalled = true;
    assert(serviceHost(link, true));
    assert(wire.size() == prefix && hostTransmittedWireBytes() == prefix);
    stalled = false;

    while (masterBufferUsed() > 0)
        assert(serviceHost(link, true));

    assert(wire.size() == MAX_LENGTH + 3 && wire[0] == header &&
           wire[1] == 255 && wire[2] == 255);
    assert(std::equal(pattern.begin(), pattern.end(), wire.begin() + 3));
    assert(hostTransmittedBytes() == MAX_LENGTH);
    assert(hostTransmittedWireBytes() == MAX_LENGTH + 3 && hostTransmittedRecords() == 1);
    assert(!hostHasPendingFrame() && hostRetainedPayloadBytes() == 0);

    // Two records stay in original FIFO order across short writes.
    assert(enqueuePayload(0, 1, pattern.data(), 128));
    assert(enqueuePayload(1, 0, pattern.data() + 128, 17));
    assert(serviceHost(link, true));
    assert(wire[MAX_LENGTH + 3] == 0x10);
    assert(wire[MAX_LENGTH + 3 + 131] == 0x40);
    assert(hostTransmittedBytes() == MAX_LENGTH + 145);
    assert(hostTransmittedWireBytes() == MAX_LENGTH + 154 && hostTransmittedRecords() == 3);

    selections = responseOffset = 0;
    wrongLength = true;
    assert(!spiReadPayload(3, 2, MAX_LENGTH, capturePayloadScratch, MAX_LENGTH,
                           50, received, &header));
    assert(!selected && selections == 2 && responseOffset == 3 && received == 0);

    assert(enqueuePayload(0, 0, pattern.data(), 128));
    captureQueueBlocked() = true;
    assert(serviceHost(link, true) && !hostHasPendingFrame());
    assert(masterBufferUsed() == 131);
    captureQueueBlocked() = false;
    assert(!serviceHost({connected, failedWrite}, true));
    assert(hostHasFault() && masterBufferUsed() == 131 && hostHasPendingFrame());

    std::cout << "ESP32 transport: full compact READ, wrapped FIFO, partial/zero writes, "
                 "fault retention and accounting passed\n";
}

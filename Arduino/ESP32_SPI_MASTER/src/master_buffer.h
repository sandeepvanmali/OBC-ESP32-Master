
#ifndef OBC_MASTER_BUFFER_H
#define OBC_MASTER_BUFFER_H

#include "config.h"

// Master circular buffer capacity
constexpr uint32_t MASTER_BUFFER_CAPACITY = 65535UL + 3;

// Internal metadata header size
constexpr uint32_t MASTER_RECORD_HEADER_SIZE = 3;

// Payload identification
struct PayloadInfo
{
    uint8_t slaveID;
    uint8_t channelID;
    uint16_t length;
    uint8_t responseHeader;
};
bool enqueuePayloadWithHeader(
    uint8_t responseHeader,
    const uint8_t *payload,
    uint32_t length
);

// Initialize master buffer
bool allocateMasterBuffer();
void initializeMasterBuffer();

// Store a complete payload record
bool enqueuePayload(
    uint8_t slaveID,
    uint8_t channelID,
    const uint8_t *payload,
    uint32_t length
);

// Retrieve oldest payload record
bool dequeuePayload(
    PayloadInfo &info,
    uint8_t *payload,
    uint32_t capacity
);

// The host worker keeps the oldest record in the FIFO until it is accepted.
bool peekMasterRecordSize(uint32_t &recordSize);
bool copyMasterRecordBytes(uint32_t recordSize, uint32_t offset,
                           uint8_t *destination, uint32_t length);
bool consumeMasterRecord(uint32_t recordSize);

// Buffer statistics
uint32_t masterBufferUsed();
uint32_t masterBufferFree();

// Buffer self-test
bool testMasterBuffer();

#endif


#ifndef OBC_HOST_MANAGER_H
#define OBC_HOST_MANAGER_H

#include "host_protocol.h"
#include "master_buffer.h"

// ====================================
// HOST TRANSPORT INTERFACE
// ====================================

struct HostLink
{
    // Check whether the transport session is active
    bool (*connected)();

    // Transmit bytes
    // Positive: bytes accepted
    // Zero: transport temporarily busy
    // Negative: transport failure
    int (*writeBytes)(
        const uint8_t *data,
        uint32_t length
    );
};

// ====================================
// HOST TRANSMISSION FUNCTIONS
// ====================================

// Service outgoing host communication
bool serviceHost(
    const HostLink &link,
    bool allowData
);

// Check communication failure
bool hostHasFault();

// Check pending transmission
bool hostHasPendingFrame();

// ====================================
// TRANSMISSION STATISTICS
// ====================================

// Payload bytes accepted by the local transport
uint64_t hostTransmittedBytes();

// Total packet bytes accepted
uint64_t hostTransmittedWireBytes();

// Number of completed outgoing frames
uint64_t hostTransmittedRecords();

// Payload retained outside the FIFO, for desktop accounting compatibility
uint32_t hostRetainedPayloadBytes();

#endif

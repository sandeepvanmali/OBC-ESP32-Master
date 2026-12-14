#ifndef OBC_CAPTURE_SCRATCH_H
#define OBC_CAPTURE_SCRATCH_H

#include "config.h"

// Simulation and hardware capture are mutually exclusive. Only the
// main task uses this buffer. The UART worker reads from the FIFO.
constexpr uint32_t CAPTURE_SCRATCH_CAPACITY = 65535UL;
extern uint8_t *capturePayloadScratch;
bool allocateCaptureScratch();

#endif

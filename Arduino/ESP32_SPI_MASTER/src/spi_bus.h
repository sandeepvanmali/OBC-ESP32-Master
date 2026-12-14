
#ifndef OBC_SPI_BUS_H
#define OBC_SPI_BUS_H

#include "config.h"

// Initialize physical SPI interface
struct SpiPins;
bool initializeSPIBus(const SpiPins &pins);

// Deselect all FPGA slaves
void deselectAllSlaves();

// Begin communication with one slave
bool beginSlaveTransaction(uint8_t slaveID);

// End current SPI transaction
void endSlaveTransaction();

// Transfer one or more bytes
bool spiTransferBytes(
    const uint8_t *txData,
    uint8_t *rxData,
    uint32_t length
);

// Check SPI transaction status
bool isSPITransactionActive();

#endif

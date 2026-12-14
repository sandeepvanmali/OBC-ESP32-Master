#include "spi_bus.h"
#include <SPI.h>
#include <driver/gpio.h>
#include <cstring>

namespace
{
bool initialized = false;
bool active = false;
int chipSelect[NUM_SLAVES];
// Arduino-ESP32's block API accesses FIFO data as 32-bit words.
uint32_t txWords[16];
uint32_t rxWords[16];

bool availablePin(int pin, bool output)
{
    // Classic ESP32 UART0 and the flash bus are reserved.
    if (!GPIO_IS_VALID_GPIO(pin) || pin == 1 || pin == 3 ||
        (pin >= 6 && pin <= 11))
        return false;

    return !output || GPIO_IS_VALID_OUTPUT_GPIO(pin);
}

bool usesSlave(uint8_t slave)
{
    return OPERATING_MODE == OperatingMode::Capture || slave == DIAGNOSTIC_SLAVE;
}
}

bool initializeSPIBus(const SpiPins &pins)
{
    if (initialized)
        return true;

    if (!availablePin(pins.sclk, true) || !availablePin(pins.miso, false) ||
        !availablePin(pins.mosi, true) || pins.sclk == pins.miso ||
        pins.sclk == pins.mosi || pins.miso == pins.mosi)
        return false;

    for (uint8_t slave = 0; slave < NUM_SLAVES; ++slave)
    {
        if (!usesSlave(slave))
            continue;

        const int pin = pins.chipSelect[slave];
        if (!availablePin(pin, true) || pin == pins.sclk ||
            pin == pins.miso || pin == pins.mosi)
            return false;

        for (uint8_t previous = 0; previous < slave; ++previous)
            if (usesSlave(previous) && pin == pins.chipSelect[previous])
                return false;
    }

    for (uint8_t slave = 0; slave < NUM_SLAVES; ++slave)
    {
        if (!usesSlave(slave))
            continue;

        chipSelect[slave] = pins.chipSelect[slave];
        const auto pin = static_cast<gpio_num_t>(chipSelect[slave]);
        if (gpio_set_level(pin, 1) != ESP_OK ||
            gpio_set_direction(pin, GPIO_MODE_OUTPUT) != ESP_OK)
            return false;
    }

    initialized = SPI.begin(pins.sclk, pins.miso, pins.mosi, -1);
    return initialized;
}

void deselectAllSlaves()
{
    if (!initialized)
        return;
    for (uint8_t slave = 0; slave < NUM_SLAVES; ++slave)
        if (usesSlave(slave))
            gpio_set_level(static_cast<gpio_num_t>(chipSelect[slave]), 1);
}

bool beginSlaveTransaction(uint8_t slaveID)
{
    if (!initialized || active || slaveID >= NUM_SLAVES || !usesSlave(slaveID))
        return false;

    SPI.beginTransaction(SPISettings(SPI_CLOCK_HZ, MSBFIRST, SPI_MODE0));
    if (gpio_set_level(static_cast<gpio_num_t>(chipSelect[slaveID]), 0) != ESP_OK)
    {
        SPI.endTransaction();
        return false;
    }

    active = true;
    return true;
}

void endSlaveTransaction()
{
    if (!active)
        return;

    deselectAllSlaves();
    SPI.endTransaction();
    active = false;
}

bool isSPITransactionActive() { return active; }

bool spiTransferBytes(const uint8_t *txData, uint8_t *rxData, uint32_t length)
{
    if (!active)
        return false;

    // Keep CS under the transaction layer's control across all FIFO chunks.
    while (length > 0)
    {
        const uint32_t count = length < sizeof(txWords) ? length : sizeof(txWords);
        std::memset(txWords, 0, sizeof(txWords));
        if (txData)
        {
            std::memcpy(txWords, txData, count);
            txData += count;
        }
        SPI.transferBytes(reinterpret_cast<const uint8_t *>(txWords),
                          rxData ? reinterpret_cast<uint8_t *>(rxWords) : nullptr, count);
        if (rxData)
        {
            std::memcpy(rxData, rxWords, count);
            rxData += count;
        }
        length -= count;
    }

    return true;
}

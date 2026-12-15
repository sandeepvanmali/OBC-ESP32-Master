#include "src/spi_bus.h"
#include "src/spi_transaction.h"

namespace
{
constexpr uint8_t SLAVE = DIAGNOSTIC_SLAVE;
constexpr uint8_t CHANNEL = DIAGNOSTIC_CHANNEL;
constexpr uint32_t EXPECTED_OCCUPANCY = 528;
static_assert(OPERATING_MODE == OperatingMode::Diagnostic, "This test selects one FPGA.");
static_assert(SLAVE == 0 && CHANNEL == 2, "Use the virtual FPGA address and channel.");
static_assert(SPI_CLOCK_HZ == 1000000 && RESPONSE_WAIT_US == 50,
              "Use the known Wokwi test timing.");

uint8_t payload[EXPECTED_OCCUPANCY];

uint8_t expectedByte(uint32_t position)
{
    // Match the virtual FPGA's payload_byte() on a fresh simulator boot.
    return static_cast<uint8_t>(position ^ (position >> 8) ^ (position >> 16) ^
                                (position >> 24) ^ (SLAVE * 61u + CHANNEL * 17u));
}

void runReadTest()
{
    uint32_t occupancy = 0;
    constexpr unsigned STATUS_ATTEMPTS = 3;
    bool ready = false;
    for (unsigned attempt = 1; attempt <= STATUS_ATTEMPTS; ++attempt)
    {
        ready = spiReadStatus(SLAVE, CHANNEL, RESPONSE_WAIT_US, occupancy);
        Serial.printf("Initial STATUS attempt %u/%u: %s\n", attempt, STATUS_ATTEMPTS,
                      ready ? "OK" : "failed");
        if (ready)
            break;
    }
    if (!ready)
    {
        Serial.println("FAIL: initial STATUS transaction failed");
        return;
    }
    Serial.printf("STATUS before READ: %u bytes\n", static_cast<unsigned>(occupancy));
    if (occupancy != EXPECTED_OCCUPANCY)
    {
        Serial.println("FAIL: expected 528 bytes before READ");
        return;
    }

    uint32_t received = 0;
    if (!spiReadPayload(SLAVE, CHANNEL, occupancy, payload, sizeof(payload),
                        RESPONSE_WAIT_US, received) || received != occupancy)
    {
        Serial.println("FAIL: READ transaction failed or returned an incorrect length");
        return;
    }
    Serial.printf("READ: %u bytes received\n", static_cast<unsigned>(received));

    uint32_t mismatches = 0;
    for (uint32_t index = 0; index < received; ++index)
    {
        const uint8_t expected = expectedByte(index);
        if (payload[index] != expected)
        {
            if (mismatches == 0)
            {
                Serial.printf("First mismatch at byte %u: expected %02X, received %02X\n",
                              static_cast<unsigned>(index), static_cast<unsigned>(expected),
                              static_cast<unsigned>(payload[index]));
            }
            ++mismatches;
        }
    }
    Serial.printf("Payload mismatches: %u\n", static_cast<unsigned>(mismatches));

    if (!spiReadStatus(SLAVE, CHANNEL, RESPONSE_WAIT_US, occupancy))
    {
        Serial.println("FAIL: final STATUS transaction failed");
        return;
    }
    Serial.printf("STATUS after READ: %u bytes\n", static_cast<unsigned>(occupancy));

    if (mismatches != 0 || occupancy != 0)
    {
        Serial.println("FAIL: payload mismatch or nonzero remaining occupancy");
        return;
    }
    Serial.println("PASS: all 528 payload bytes verified, remaining occupancy 0");
}
}

void setup()
{
    Serial.setTxBufferSize(0);
    Serial.begin(UART_BAUD, SERIAL_8N1);
    Serial.setDebugOutput(false);
    Serial.println("SPI READ test: FPGA 0, channel 2");

    if (!initializeSPIBus(SPI_PINS))
    {
        Serial.println("FAIL: SPI initialization failed");
        return;
    }
    runReadTest();
}

void loop()
{
    delay(1000);
}

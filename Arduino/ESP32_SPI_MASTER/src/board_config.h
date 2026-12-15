#pragma once

enum class OperatingMode { Simulation, Diagnostic, Capture };

// Start with one FPGA and compact STATUS polling. Select Capture for four slaves.
constexpr OperatingMode OPERATING_MODE = OperatingMode::Diagnostic;
struct SpiPins
{
    int sclk;
    int miso;
    int mosi;
    int chipSelect[4];
};

// Provisional ESP32-DevKitC V4 / ESP32-WROOM layout. Verify the guide's board
// schematic, exposed pins and FPGA I/O voltage before wiring or powering.
constexpr SpiPins SPI_PINS = {
    18,                  // SCLK
    19,                  // MISO
    23,                  // MOSI
    {25, 26, 27, 32},     // Active-low CS for FPGA addresses 0 through 3
};
constexpr uint8_t DIAGNOSTIC_SLAVE = 0;
constexpr uint8_t DIAGNOSTIC_CHANNEL = 2;

constexpr uint32_t SPI_CLOCK_HZ = 1000000;
constexpr uint32_t RESPONSE_WAIT_US = 50;
constexpr uint32_t UART_BAUD = 115200;
constexpr uint32_t HOST_STACK_BYTES = 4096;
// At 115200 baud one maximum record occupies the line for about 5.69 s (8N1).
constexpr uint32_t SPACE_WAIT_MS = 9600;

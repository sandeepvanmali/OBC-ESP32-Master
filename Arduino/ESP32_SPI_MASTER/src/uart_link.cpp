#include "uart_link.h"
#include "capture_log.h"
#include <driver/uart.h>
#include <atomic>
#include <cstring>

namespace
{
std::atomic<bool> sessionStarted{false};

bool uartSessionStarted() { return sessionStarted.load(); }

int uartWriteBytes(const uint8_t *data, uint32_t length)
{
    // UART0 has no driver TX ring. Return what fits in the hardware FIFO now.
    return uart_tx_chars(UART_NUM_0, reinterpret_cast<const char *>(data), length);
}

const HostLink uartLink = {uartSessionStarted, uartWriteBytes};
}

bool initializeUartLink()
{
    Serial.setTxBufferSize(0);
    Serial.begin(UART_BAUD, SERIAL_8N1);
    Serial.setDebugOutput(false);
    return uart_is_driver_installed(UART_NUM_0);
}

bool uartStartRequested()
{
    constexpr char command[] = "OBC START 1";
    static char line[sizeof(command)];
    static size_t length = 0;
    static bool overflow = false;

    while (Serial.available() > 0)
    {
        const int byte = Serial.read();
        if (byte == '\n')
        {
            const bool matches = !overflow && length == sizeof(command) - 1 &&
                std::memcmp(line, command, length) == 0;
            length = 0;
            overflow = false;
            if (matches)
                return true;
        }
        else if (byte != '\r')
        {
            if (length < sizeof(line))
                line[length++] = static_cast<char>(byte);
            else
                overflow = true;
        }
    }

    return false;
}

void startUartSession()
{
    OBC_LOG.mute();
    Serial.print("\nOBC CAPTURE 1\n");
    Serial.flush();
    sessionStarted.store(true);
}

bool uartStopRequested()
{
    while (Serial.available() > 0)
        if (Serial.read() == 0x03)
            return true;
    return false;
}

const HostLink &getUartHostLink() { return uartLink; }

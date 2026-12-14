#pragma once

#include <Arduino.h>

class CaptureLog final : public Print
{
public:
    using Print::write;

    size_t write(uint8_t byte) override
    {
        return muted ? 1 : Serial.write(byte);
    }

    void mute() { muted = true; }

private:
    bool muted = false;
};

extern CaptureLog OBC_LOG;

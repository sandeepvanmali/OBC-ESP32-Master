#pragma once

#include "host_manager.h"

bool initializeUartLink();
bool uartStartRequested();
void startUartSession();
bool uartStopRequested();
const HostLink &getUartHostLink();

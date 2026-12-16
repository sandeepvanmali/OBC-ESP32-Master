# Arduino GIGA R1 — compact SPI without CRC16

This standalone copy comes from the GIGA reference in OBC-ESP32-Master at 206edd2. The active compact protocol was already free of CRC16. This package excludes reliable_protocol.h, reliable_transaction.h, reliable_transaction.cpp and the legacy reliability and recovery tests. The scheduler, FSM, FIFO and Ethernet capture path are unchanged.

## First run

1. Extract the entire ZIP. In Arduino IDE use Arduino Mbed OS GIGA Boards 4.6.0 and Arduino Ethernet 2.0.2.
2. Open `Arduino/GIGA_SPI_MASTER_TEST/GIGA_SPI_MASTER_TEST.ino`. Keep all sibling source files together.
3. Select Arduino GIGA R1, its M7 core and the correct port. The default `requestedMode` is `MODE_SIMULATION`. Verify and upload for a board-only test. Open Serial Monitor at 115200 for diagnostics.
4. For an attached FPGA use `MODE_SPI_DIAGNOSTIC` to poll address 0, channel 2. Confirm pin mapping, mode 0 and slave timing before connecting. The original SPI setting is 20 MHz with a 50 µs response wait. For a 1 MHz bring-up set `SPI_CLOCK_HZ` in config.h to `1000000UL` and rebuild.
5. For `MODE_HARDWARE_CAPTURE`, check ethernet_link.cpp and the Ethernet hardware first. The default PC address is 192.168.10.1 and the GIGA address is 192.168.10.2. From the extracted project root run `python3 OBC_HOST_PC/host_receiver.py` on the PC before starting the master. Binary data travels over TCP port 5001.

## Wire format

For FPGA 0 channel 2 with 528 bytes, STATUS sends `20` and expects `20 02 10`. READ sends `24 02 10` and expects `20 02 10` plus exactly 528 bytes. The command and response use separate CS windows. No application CRC trailer is sent or expected. Address, ACK and length validation remain. These checks cannot detect arbitrary payload corruption.

## Verification

Compiled for arduino:mbed_giga:giga. Run `bash run_tests.sh` on macOS or Linux with a C++17 compiler. All six desktop tests passed. No physical GIGA or FPGA run was performed.
